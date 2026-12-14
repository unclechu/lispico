(define "TREE" (+ 1 2))
(println "This never executes")
(error-poly "Number: " 1_000 ", AST: " TREE ", reduced: " (descend (+ 20 22)))
