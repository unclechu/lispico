; The first step sees the preceding result, even outside a context.
(+ 10 5)
(series
  (* (last-val) 2)
  (+ (last-val) 12))
(assert (== (last-val) 42))

; The enclosing scope owns both the local and the deferred assignment.
(var "seen" 0)
(do
  (series
    (local "n" 41)
    (defer (set "seen" n)))
  (assert (== seen 0))
  (set "n" (+ n 1)))
(assert (== seen 42))

; Re-enter the series at the label, skipping the initial increment.
(var "count" 0)
(series
  (set "count" (+ count 1))
  (label "again")
  (set "count" (+ count 1)))
(if (== count 2) (goto again))
(assert (== count 3))
(series seen)
