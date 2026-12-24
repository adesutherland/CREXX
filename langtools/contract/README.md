# crexx-contract

`crexx-contract` exports a compiled Level B interface method as
`crexx.operation-contract/1` JSON. Its flags, field conventions and version
rules follow the [operation contract guide](../../docs/books/crexx_programming_guide/operation_contracts.md).
For example, export an operation and check it against a previously released contract with

```sh
crexx-contract --rxbin example.rxbin --operation example.service.execute \
  --contract-version 1.1.0 --previous released.json --output current.json
```

The command reads the validated RXBIN 008 graph with `llrxbin` and resolves
types and argument descriptors through `llrxgraph`. It follows the operation
and error payloads, flattens inherited fields, and preserves recursive record
references by name. It opens the output after validating the options, graph,
reachable payloads and any previous contract. Diagnostics go to standard error.

`llcrexx_contract_generation` checks compiler and assembler fixtures.
`llcrexx_contract_parity` checks the expected JSON and CLI diagnostics,
including inherited and recursive fields.
