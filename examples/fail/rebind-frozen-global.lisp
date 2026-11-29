(var "foo" 10) (freeze "foo") (rebind "foo" 20) ; Frozen globals cannot be rebound
