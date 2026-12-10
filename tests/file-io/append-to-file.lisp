; Use an immutable filename view without its own NUL terminator.
(var "filename" (str (arr-get args 1) "unused suffix"))
(var "destination" (str-take filename (str-size (arr-get args 1))))
(var "contents" (read-file (arr-get args 0)))
(append-file destination contents "" contents)
