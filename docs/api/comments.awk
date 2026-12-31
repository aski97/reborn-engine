# Our comments as Doxygen reads them: the description that opens a file, its examples as code, and
# the plain comments of fields and enum values. One line in, one line out, but for an example with no
# blank line after it: the line numbers in the pages and in the warnings stay right.

# A blank line of a comment, held until the next one says what it is: it may open or close an example.
function flush_blank(text) {
    if (held) { print text; held = 0 }
}

# The second comment of a file, after the license.
/^\/\*$/ && ++blocks == 2 { print "/** @file"; inside = 1; next }

/^(typedef )?(struct|enum|union)[^;]*\{$/ { body = 1 }
/^\}/ { body = 0 }

{
    if (body && !inside) {
        if ($0 ~ /^[ \t]+\/\*([^*]|$)/) sub(/\/\*/, "/**")
        else if ($0 ~ /[^ \t].*[ \t]\/\*[^*]/) sub(/\/\*/, "/**<")
    }
    if (inside && /^ \*$/) { flush_blank(" *"); held = 1; next }
    # Three spaces after the star, not under a tag, whose lines go on indented.
    if (inside && !tag && !code && held && /^ \*   /) { flush_blank(" * @code{.c}"); code = 1 }
    else if (code && !/^ \*  /) {
        if (held) flush_blank(" * @endcode")
        else if (/^ \*\//) sub(/\*\//, "* @endcode */")
        else print " * @endcode"
        code = 0
    }
    flush_blank(" *")
    if (/^ \* @/) tag = 1
    if (/\/\*/) inside = 1
    # <user> in a sentence is a part to fill in, not a tag of the page.
    if (inside && !code && !/`/) gsub(/<[a-z ]+>/, "\\\\&")
    if (/\*\//) { inside = 0; tag = 0; code = 0 }
    print
}
