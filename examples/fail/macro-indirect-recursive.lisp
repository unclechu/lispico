(macro "foo" (args) (expand-macro "bar"))
(macro "bar" (args) (expand-macro "foo"))
(expand-macro "foo")
