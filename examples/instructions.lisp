; Parse-time instructions are collected for the host, not evaluated.
(instruction "symbols-capacity" 4096)
(instruction "print-result")
(instruction "custom-host-setting" "unicode" 123 -4 1.5)

; An instruction can contribute zero arguments inside an ordinary list.
(assert (== (+ 10 (instruction "inside-list" "ok") 20) 30))
(do
  (instruction "inside-do")
  (assert true))

; Parser-owned behavior for include-once is deliberately not implemented yet.
(instruction "include-once")
(+ 100 23)
