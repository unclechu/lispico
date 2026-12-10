; Like (write-file), (append-file) accepts multiple string fragments.
(append-file "/dev/null" "abc\0def" "" "ghi")
(append-file "/dev/stdout" "Hello" " from append-file!\n")
(append-file "/dev/stderr" "Hello" " from append-file on stderr!\n")
