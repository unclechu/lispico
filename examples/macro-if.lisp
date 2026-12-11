(define "LIMIT" 20)

(macro "choose" (args "value")
  (macro-if (== (type-of value) u32)
    (seq
      (define "temporary" (descend (+ value LIMIT)))
      (macro-defer (undefine "temporary"))
      (descend temporary)
      2)
    (macro-if (== (type-of value) s)
      (seq 40 2)
      (error "Unsupported input: " (show value)))))

(assert (== (+ (expand-macro "choose" 20)) 42))
(assert (== (+ (expand-macro "choose" "text")) 42))
(macro-assert (== (kind-of "temporary") empty-kind))

(macro-if (or true (get "missing"))
  (println "Selected branch")
  (error "Unselected branch"))

(+ 1 (macro-if false (error) (seq 20 21)))
