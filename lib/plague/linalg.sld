(define-library (plague linalg)
  (export matrix matrix? matrix-rows matrix-cols matrix-ref matrix->vector
          matrix* matrix-solve)
  (import (scheme base) (scheme eval) (scheme repl))
  (begin
    (define host (interaction-environment))
    (define matrix (eval '%linalg-matrix host))
    (define matrix? (eval '%linalg-matrix? host))
    (define matrix-rows (eval '%linalg-rows host))
    (define matrix-cols (eval '%linalg-cols host))
    (define matrix-ref (eval '%linalg-ref host))
    (define matrix->vector (eval '%linalg-vector host))
    (define matrix* (eval '%linalg-multiply host))
    (define matrix-solve (eval '%linalg-solve host))))
