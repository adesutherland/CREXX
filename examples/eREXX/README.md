# eREXX examples

These examples demonstrate the line-oriented eREXX extensions implemented by
RXPP. They are independent of the FORTRAN compiler examples.

Supported examples include:

- typed two- and three-dimensional matrices, lowered to one-dimensional
  cREXX arrays;
- `.matrix` parameters and matrix-valued procedure results;
- enumerations;
- compile-time constants;
- compound assignments;
- f-strings with variables, expressions, arrays, and matrix elements;
- runtime assertions with optional messages.

Each `*.graph.build` file builds and runs one example. For example:

```powershell
.\cmake-build-release\bin\rxbuild.exe `
  examples\eREXX\erexx_assert.graph.build `
  -keep -verbose1
```

The transformation remains deliberately line-oriented. Ordinary cREXX lines,
unknown names, strings, and comments are preserved where the eREXX pass cannot
identify a supported construct.
