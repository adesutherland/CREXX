## Migrating from `reradix`

Use the `.rexx` method with the source value as the receiver. Supply
`classlib.rxbin` and `library.rxbin`.

```rexx
import rexx
say .rexx("f81").reradix(16, 10).toString()    /* 3969 */
say .rexx("00001").reradix(2, 16).toString()   /* 01 */
```

Both radices must be in the range 2 through 16. The subject is an
unsigned, nonempty sequence of ASCII digits and letters A through F,
ignoring case. A digit outside the source radix or an invalid argument
signals `INVALID_ARGUMENTS`. Output uses uppercase letters. Binary to hex
keeps one digit per group of up to four bits, and hex to binary gives
four bits per digit. Other conversions drop redundant leading zeros.
