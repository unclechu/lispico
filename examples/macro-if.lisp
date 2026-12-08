(define "LIMIT" 20)

(macro "choose" (args "value")
  (macro-if (macro-type-is value u32)
    (seq
      (define "temporary" (+ value LIMIT))
      (macro-defer (undefine "temporary"))
      (descend temporary)
      2)
    (macro-if (macro-type-is value s)
      (seq 40 2)
      (error "Unsupported input: " (macro-show value)))))

(assert (== (+ (expand-macro "choose" 20)) 42))
(assert (== (+ (expand-macro "choose" "text")) 42))
(macro-assert (macro-not-defined "temporary"))

(macro-if (or true (macro-get "missing"))
  (println "Selected branch")
  (error "Unselected branch"))

(+ 1 (macro-if false (error) (seq 20 21)))
