; Computed values are snapshots of the restricted parse-time environment.
(define "WIDTH" 80)
(define "HEIGHT" 25)
(define "CAPACITY" (descend (* WIDTH HEIGHT)))
(macro-assert (== CAPACITY 2000))
(macro-assert (== (stringify (descend (+ 1_000 2_000))) "3000"))
(macro-assert (== (show (descend (pow 2 10))) "TYPE_U32(1024)"))
(macro-assert (== (mod 15 4) 3))
(macro-assert (or true (/ 1 0)))

; Definitions and macro parameters retain their normal ordering.
(macro "calculate" (args "pi")
  (macro-assert (== (+ pi 1) 3))
  (define "pi" 4)
  (macro-assert (== (* pi 2) 8))
  (undefine "pi")
  (macro-assert (== (+ pi 1) 3)))
(expand-macro "calculate" 2)
(macro-assert (== (kind-of "pi") empty-kind))
(define "pi" 3.0)
(macro-assert (== (* pi 2.0) 6.0))
(assert (> pi 3.0))

(println (descend (str "Capacity: " (type s CAPACITY))))
