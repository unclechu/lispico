; Discard returns SYM_EMPTY regardless of the evaluated argument’s kind.
(assert (== (type-of (discard 42)) void))
(assert (== (type-of (discard "some text")) void))
(assert (== (type-of (discard (arr 1 2 3))) void))
(assert (== (type-of (discard empty)) void))
(assert (== (type-of (discard (str "hello" " world"))) void))

; The argument evaluates once and its side effects are retained.
(var "counter" 0)
(assert (== (type-of (discard (set "counter" (+ counter 1)))) void))
(assert (== counter 1))
(assert (== (type-of (discard (do (set "counter" (+ counter 1)) 99))) void))
(assert (== counter 2))

; It is an ordinary native function, including for dynamic invocation.
(assert (== (type-of (call "discard" 123)) void))
(assert (== (type-of (apply "discard" (arr 123))) void))

; A nonlocal return from the argument still exits the enclosing function.
(fn "discard-return" (discard (return 91)))
(assert (== (discard-return) 91))

; The program itself also returns SYM_EMPTY.
(discard 777)
