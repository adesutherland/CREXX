// cREXX License (MIT). Bounded native semantic-IR prototype.
#ifndef CREXX_RESEARCH_RXIR_DIALECT_H
#define CREXX_RESEARCH_RXIR_DIALECT_H

#include "mlir/IR/Dialect.h"
#include "mlir/IR/OpDefinition.h"

namespace crexx::rxir {

// These containers retain llir block boundaries and exact wire identities. CFG
// edits are deliberately outside this prototype; branches remain opaque anchors.
class BlockOp : public mlir::Op<BlockOp, mlir::OpTrait::ZeroOperands,
                                 mlir::OpTrait::ZeroResults,
                                 mlir::OpTrait::OneRegion,
                                 mlir::OpTrait::SingleBlock,
                                 mlir::OpTrait::NoTerminator> {
public:
  using Op::Op;
  static llvm::StringRef getOperationName() { return "rxir.block"; }
  static llvm::ArrayRef<llvm::StringRef> getAttributeNames() { return {}; }
};

class ConstantOp : public mlir::Op<ConstantOp, mlir::OpTrait::ZeroOperands,
                                    mlir::OpTrait::OneResult,
                                    mlir::OpTrait::ConstantLike> {
public:
  using Op::Op;
  static llvm::StringRef getOperationName() { return "rxir.constant"; }
  static llvm::ArrayRef<llvm::StringRef> getAttributeNames() { return {}; }
  mlir::LogicalResult verify();
  mlir::OpFoldResult fold(llvm::ArrayRef<mlir::Attribute> operands);
};

// Checked source arithmetic: deliberately no wrapping-arithmetic lowering and
// no purity interface. A failed fold must keep the runtime signal operation.
class CheckedIntOp : public mlir::Op<CheckedIntOp,
                                      mlir::OpTrait::NOperands<2>::Impl,
                                      mlir::OpTrait::OneResult> {
public:
  using Op::Op;
  static llvm::StringRef getOperationName() { return "rxir.checked_int"; }
  static llvm::ArrayRef<llvm::StringRef> getAttributeNames() { return {}; }
  mlir::LogicalResult verify();
  mlir::OpFoldResult fold(llvm::ArrayRef<mlir::Attribute> operands);
};

// Unknown effects pin every unhandled operation, and prevent generic DCE or
// motion. Input/result identities and exact metadata stay in llir_image.
class AnchorOp : public mlir::Op<AnchorOp, mlir::OpTrait::VariadicOperands,
                                  mlir::OpTrait::VariadicResults> {
public:
  using Op::Op;
  static llvm::StringRef getOperationName() { return "rxir.anchor"; }
  static llvm::ArrayRef<llvm::StringRef> getAttributeNames() { return {}; }
};

// One observation per candidate, retained even after folding its producer. It
// records the existing wire operation/result to update, without allocating SSA
// identities in the exported llir graph.
class RecordOp : public mlir::Op<RecordOp, mlir::OpTrait::OneOperand,
                                  mlir::OpTrait::ZeroResults> {
public:
  using Op::Op;
  static llvm::StringRef getOperationName() { return "rxir.record"; }
  static llvm::ArrayRef<llvm::StringRef> getAttributeNames() { return {}; }
};

class RxirDialect final : public mlir::Dialect {
public:
  explicit RxirDialect(mlir::MLIRContext *context);
  static llvm::StringRef getDialectNamespace() { return "rxir"; }
  mlir::Operation *materializeConstant(mlir::OpBuilder &builder,
                                     mlir::Attribute value, mlir::Type type,
                                     mlir::Location location) override;
};

} // namespace crexx::rxir
#endif
