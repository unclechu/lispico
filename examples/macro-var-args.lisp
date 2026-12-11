(macro "sum" (var-args "first")
  (macro-assert (>= argc 1))
  (+ first
    (define "i" 1)
    (macro-while (< i argc)
      (macro-get-arg i)
      (define "i" (descend (+ i 1))))
    (undefine "i")))

(expand-macro "sum" 10 (+ 10 20) 2)
