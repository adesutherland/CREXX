// cREXX License (MIT). Exact llir v2 interchange, not a source frontend.
#ifndef CREXX_RESEARCH_RXIR_LLIR_IMAGE_H
#define CREXX_RESEARCH_RXIR_LLIR_IMAGE_H

#include "mlir/IR/BuiltinOps.h"
#include "mlir/IR/OwningOpRef.h"
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace crexx::rxir {

struct Signature {
  std::string name, state, failure, termination;
  std::array<std::vector<uint32_t>, 3> fields;
  bool terminal = false;
  uint32_t minimum = 0, maximum = 0;
};

struct Schema {
  std::vector<std::string> types;
  std::vector<Signature> operations;
  bool typedG = false;
  uint32_t int64Type = 0;
};

struct Table {
  uint32_t width = 0;
  std::vector<uint32_t> cells;
  uint32_t count() const;
  uint32_t get(uint32_t row, uint32_t column) const;
  uint32_t &at(uint32_t row, uint32_t column);
};

struct Image {
  static constexpr uint64_t byteLimit = 64ULL * 1024 * 1024;
  static constexpr uint64_t entryLimit = 1000000;
  std::string manifest;
  Schema schema;
  std::array<Table, 13> tables;
  std::vector<std::string> pool;

  static Image decode(const std::string &bytes);
  void verify() const;
  std::string encode() const;
  const Table &table(unsigned id) const { return tables.at(id - 1); }
  Table &table(unsigned id) { return tables.at(id - 1); }
  const std::string &bytes(uint32_t poolId) const;
  const Signature &signature(uint32_t opcode) const;
  std::string foldKind(uint32_t opcode) const;
};

// The complete original wire image is retained as an immutable module attribute.
// Opaque operations carry conservative effects; same-block scalar slot facts are
// discarded at every unknown/effectful operation or possibly failing arithmetic.
mlir::OwningOpRef<mlir::ModuleOp> importImage(mlir::MLIRContext &context,
                                           const Image &image,
                                           const std::string &wireImage);
// Only successful checked-int candidates become core.constant. Same CFG,
// operation/result IDs, origin IDs and schema; rebuild only operand row offsets.
uint64_t exportFolds(mlir::ModuleOp module, Image &image);

} // namespace crexx::rxir
#endif
