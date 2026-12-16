(import (scheme base) (scheme eval) (scheme repl))
(define tick! (eval 'tick! (interaction-environment)))
(if (not (= 42 (tick! 2))) (error "unexpected native result"))
