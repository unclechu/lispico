; Stringification of an unreduced tree never invokes its functions.
(define "TREE" (+ 1 2 bar))
(define "UNSAFE" (/ 1 0))
(define "ITEMS" (seq 1 2 3))
(define "EMPTY" (seq))
(define "NESTED" (seq 1 (seq) (seq 2 3) 4))
(define "FLAG")
(macro-assert (== (stringify TREE) "(+ 1 2 bar)"))
(macro-assert (== (stringify UNSAFE) "(/ 1 0)"))
(macro-assert (== (stringify ITEMS) "1 2 3"))
(macro-assert (== (stringify EMPTY) ""))
(macro-assert (== (stringify NESTED) "1 2 3 4"))
(macro-assert (== (stringify FLAG) "1"))
(macro-assert (== (stringify (expand TREE)) "(+ 1 2 bar)"))
(macro-assert (== (stringify (println "abc")) "(println \"abc\")"))

; Named and indexed argument inspection preserve the unreduced syntax.
(macro "inspect" (args "x")
  (macro-assert (== (stringify x) "(+ 2 3)"))
  (macro-assert (== (stringify (macro-get-arg 0)) "(+ 2 3)"))
  (macro-assert (== (stringify (descend x)) "5")))
(expand-macro "inspect" (+ 2 3))

; Scalar spellings and direct value computations are unchanged.
(macro-assert (== (stringify 0x2A) "0x2A"))
(macro-assert (== (stringify (+ 1 2)) "3"))
(macro-assert (== (stringify (str "a" "b")) "ab"))
(println "AST stringification passed")
