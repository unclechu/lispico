(do (local "foo" (immutable-ref "text")) (freeze (var-ref "foo")) (rebind "foo" (immutable-ref "other"))) ; Frozen locals cannot be rebound
