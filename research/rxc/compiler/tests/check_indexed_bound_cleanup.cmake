# Normalize the split and fused forms of two locator releases so the caller
# can check both restored registers and the structured transfer destination.
string(REGEX REPLACE "unlink (r[0-9]+)[\r\n]+[ \t]+unlinkbr (r[0-9]+),(l[0-9]+[a-z]+)"
       "unlinkn \\1,\\2\n   br \\3" image "${image}")
string(REGEX REPLACE "unlink (r[0-9]+)[\r\n]+[ \t]+unlink (r[0-9]+)([\r\n]+)"
       "unlinkn \\1,\\2\\3" image "${image}")
