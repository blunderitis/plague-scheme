/* Private, closure-owned code. AST operands live in the source form retained
   by the closure and by every running or captured machine frame. */
typedef enum {
    BC_UNSUPPORTED, BC_LITERAL, BC_LOCAL, BC_VARIABLE, BC_OPERATOR, BC_IF, BC_QUOTE, BC_COND, BC_ELSE,
    BC_FALSE_JUMP, BC_JUMP, BC_CALL, BC_TAIL_CALL, BC_RETURN
} bc_op;

typedef struct {
    bc_op op;
    unsigned operand;
    int tail;
    ast_node_t *node;
} instruction_t;

typedef struct bytecode {
    unsigned length;
    instruction_t ins[];
} bytecode_t;

/* Larger bodies and deeper operand stacks remain on the tree evaluator. */
enum { BC_LIMIT = 128 };
typedef struct {
    environment_t *env;
    unsigned length;
    instruction_t ins[BC_LIMIT];
} emitter_t;

static int emit(emitter_t *e, bc_op op, ast_node_t *node, unsigned operand, int tail) {
    if (e->length == BC_LIMIT) return -1;
    unsigned at = e->length++;
    e->ins[at] = (instruction_t){op, operand, tail, node};
    return (int)at;
}

static int bc_expr(emitter_t *, ast_node_t *, unsigned, int);

static int emit_cond(emitter_t *, ast_node_t *, unsigned, int);

static bc_op operator_kind(binding_t *binding) {
    if (binding && binding->transformer) return BC_UNSUPPORTED;
    const char *syntax = binding ? binding->syntax : NULL;
    if (!syntax) return BC_OPERATOR;
    if (!strcmp(syntax, "if")) return BC_IF;
    if (!strcmp(syntax, "quote")) return BC_QUOTE;
    if (!strcmp(syntax, "cond")) return BC_COND;
    return BC_UNSUPPORTED;
}

static int emit_branch(emitter_t *e, bc_op kind, ast_node_t *test, ast_node_t *result,
                       ast_node_t *alternate, unsigned depth, int tail) {
    if (!bc_expr(e, test, depth, 0)) return 0;
    int branch = emit(e, BC_FALSE_JUMP, NULL, 0, 0);
    if (branch < 0 || !bc_expr(e, result, depth, tail)) return 0;
    int done = emit(e, BC_JUMP, NULL, 0, 0);
    if (done < 0) return 0;
    e->ins[branch].operand = e->length;
    if (kind == BC_COND) {
        if (!emit_cond(e, alternate, depth, tail)) return 0;
    } else if (!bc_expr(e, alternate, depth, tail)) return 0;
    e->ins[done].operand = e->length;
    return 1;
}

static int emit_cond(emitter_t *e, ast_node_t *rest, unsigned depth, int tail) {
    ast_node_t *clause = ast_car(rest), *test = ast_car(clause);
    ast_node_t *body = ast_cdr(clause), *result = ast_car(body);
    if (!result || !ast_is_nil(ast_cdr(body)) || ast_is_symbol(result)) return 0;
    if (ast_is_symbol(test)) {
        if (!ast_is_nil(ast_cdr(rest)) || !auxiliary(e->env, test, "else")) return 0;
        int guard = emit(e, BC_ELSE, rest, 0, tail);
        if (guard < 0 || !bc_expr(e, result, depth, tail)) return 0;
        e->ins[guard].operand = e->length;
        return 1;
    }
    return emit_branch(e, BC_COND, test, result, ast_cdr(rest), depth, tail);
}

static int bc_expr(emitter_t *e, ast_node_t *node, unsigned depth, int tail) {
    if (!node || depth > ARGUMENT_LIMIT || e->length == BC_LIMIT) return 0;
    if (ast_is_symbol(node)) {
        unsigned slot = 0;
        for (binding_t *b = e->env->bindings; b; b = b->next, ++slot)
            if (!strcmp(b->name, identifier_key(node)))
                return emit(e, BC_LOCAL, node, slot, 0) >= 0;
        return emit(e, BC_VARIABLE, node, 0, 0) >= 0;
    }
    if (!ast_is_pair(node)) {
        if (node->type != AST_FIXNUM && node->type != AST_FLONUM &&
            node->type != AST_BOOLEAN && node->type != AST_CHAR) return 0;
        return emit(e, BC_LITERAL, node, 0, 0) >= 0;
    }
    ast_node_t *head = ast_car(node), *args = ast_cdr(node);
    if (!ast_is_symbol(head)) return 0;
    bc_op kind = operator_kind(resolve_identifier(e->env, head));
    if (kind == BC_UNSUPPORTED) return 0;
    int guard = emit(e, kind, node, 0, tail);
    if (guard < 0) return 0;
    if (kind == BC_IF) {
        ast_node_t *arms = ast_cdr(args), *last = ast_cdr(arms);
        if (!ast_is_nil(ast_cdr(last)) ||
            !emit_branch(e, kind, ast_car(args), ast_car(arms), ast_car(last), depth, tail)) return 0;
    } else if (kind == BC_COND) {
        if (!emit_cond(e, args, depth, tail)) return 0;
    } else if (kind == BC_QUOTE) {
        if (!ast_is_symbol(ast_car(args)) || !ast_is_nil(ast_cdr(args))) return 0;
    } else {
        unsigned n = 0;
        while (ast_is_pair(args)) {
            if (++n > ARGUMENT_LIMIT || !bc_expr(e, ast_car(args), depth + n, 0)) return 0;
            args = ast_cdr(args);
        }
        if (!ast_is_nil(args) || emit(e, tail ? BC_TAIL_CALL : BC_CALL, NULL, n, 0) < 0) return 0;
    }
    e->ins[guard].operand = e->length;
    return 1;
}

static bytecode_t *compile_bytecode(environment_t *env, ast_node_t *body) {
    if (!ast_is_nil(ast_cdr(body))) return NULL;
    emitter_t e;
    e.env = env;
    e.length = 0;
    if (!bc_expr(&e, ast_car(body), 0, 1) || emit(&e, BC_RETURN, NULL, 0, 0) < 0) return NULL;
    bytecode_t *code = scm_session_alloc(sizeof(*code) + e.length * sizeof(instruction_t));
    code->length = e.length;
    memcpy(code->ins, e.ins, e.length * sizeof(instruction_t));
    return code;
}

static void run_bytecode(machine_t *m, frame_t *f) {
    for (;;) {
        const instruction_t *i = &f->code->ins[f->position++];
        switch (i->op) {
        case BC_OPERATOR: case BC_IF: case BC_QUOTE: case BC_COND: {
            ast_node_t *head = ast_car(i->node);
            binding_t *b = resolve_identifier(f->env, head);
            if (operator_kind(b) != i->op) {
                /* A previous operand may have rebound syntax. Evaluate just
                   this expression and preserve already evaluated operands. */
                f->position = i->operand;
                if (i->tail) pop(m);
                eval(m, m->env, i->node);
                return;
            }
            tick(m->vm);
            if (i->op == BC_OPERATOR) {
                tick(m->vm);
                save_value(f, binding_value(head, b));
            } else if (i->op == BC_QUOTE) {
                /* Intern only evaluated symbols. Code must not keep weak symbols alive. */
                save_value(f, scm_datum_value(ast_car(ast_cdr(i->node))));
            }
            break;
        }
        case BC_ELSE:
            if (!auxiliary(f->env, ast_car(ast_car(i->node)), "else")) {
                f->position = i->operand;
                if (i->tail) pop(m);
                clauses(m, i->node, 0, SCM_VOID);
                return;
            }
            break;
        case BC_LOCAL: {
            tick(m->vm);
            binding_t *b;
            if (f->env->bindings) {
                b = resolve_identifier(f->env, i->node);
            } else {
                b = f->env->parent->bindings;
                for (unsigned slot = 0; b && slot < i->operand; ++slot) b = b->next;
            }
            save_value(f, binding_value(i->node, b));
            break;
        }
        case BC_VARIABLE:
            tick(m->vm);
            save_value(f, binding_value(i->node, resolve_identifier(f->env, i->node)));
            break;
        case BC_LITERAL:
            tick(m->vm);
            save_value(f, scm_datum_value(i->node));
            break;
        case BC_FALSE_JUMP:
            if (!scm_is_truthy(f->args[--f->count])) f->position = i->operand;
            break;
        case BC_JUMP:
            f->position = i->operand;
            break;
        case BC_CALL: case BC_TAIL_CALL:
            f->count -= i->operand + 1;
            apply(m, f->args[f->count], i->operand, &f->args[f->count + 1]);
            if (i->op == BC_TAIL_CALL) pop(m);
            return;
        case BC_UNSUPPORTED:
            scm_runtime_error("invalid bytecode instruction");
        case BC_RETURN:
            deliver(m, f->args[0]);
            pop(m);
            return;
        }
    }
}

static int start_bytecode(machine_t *m, callable_t *p, environment_t *local) {
    if (!p->tried_bytecode) {
        p->code = compile_bytecode(local, p->body);
        p->tried_bytecode = 1;
    }
    if (!p->code) return 0;
    instruction_t *first = p->code->ins;
    if (ast_is_pair(first->node) &&
        operator_kind(resolve_identifier(local, ast_car(first->node))) != first->op) return 0;
    m->env = body_scope(m, p->env, local);
    frame_t *f = push(m, BYTECODE_RETURN);
    f->code = p->code;
    run_bytecode(m, f);
    return 1;
}
