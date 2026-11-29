(fn "change" (rebind "foo" 9)) (do (local "foo" 1) (change)) ; Function scopes do not inherit caller locals
