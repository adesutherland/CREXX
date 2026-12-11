// cREXX License (MIT). llir owns the v2 wire contract (langtools/doc/ir-design.md).
#include "LlirImage.h"
#include "RxirDialect.h"

#include "llvm/ADT/APInt.h"
#include "mlir/IR/Builders.h"
#include "mlir/IR/BuiltinAttributes.h"
#include "mlir/IR/BuiltinTypes.h"
#include "mlir/IR/Verifier.h"
#include <algorithm>
#include <charconv>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <unordered_map>

namespace crexx::rxir {
namespace {
[[noreturn]] void fail(const std::string &message) {
  throw std::runtime_error("RXIR_IMAGE: " + message);
}
void require(bool condition, const std::string &message) {
  if (!condition)
    fail(message);
}
uint32_t number(const std::string &text) {
  uint32_t result = 0;
  auto parsed = std::from_chars(text.data(), text.data() + text.size(), result);
  require(!text.empty() && parsed.ec == std::errc() &&
              parsed.ptr == text.data() + text.size(), "invalid manifest integer");
  return result;
}
bool name(const std::string &text) {
  return !text.empty() && std::all_of(text.begin(), text.end(), [](unsigned char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '_' || c == '.';
  });
}
Schema parseSchema(const std::string &manifest) {
  require(!manifest.empty() && manifest.back() == '\n', "incomplete schema manifest");
  std::istringstream input(manifest);
  std::string line;
  std::getline(input, line);
  require(line == "LLIR-SCHEMA-1", "unsupported schema manifest");
  Schema schema;
  std::map<std::string, uint32_t> families, types;
  std::set<std::string> operations;
  std::array<std::set<std::string>, 3> fieldNames;
  unsigned phase = 0, lastMode = 0;
  bool control = false;
  while (std::getline(input, line)) {
    std::istringstream fields(line);
    std::vector<std::string> words;
    std::string word;
    while (fields >> word)
      words.push_back(word);
    require(!words.empty(), "empty schema declaration");
    // Match the owner's canonical one-space, LF form; retain its exact bytes.
    std::string canonical;
    for (const auto &item : words) {
      if (!canonical.empty()) canonical += ' ';
      canonical += item;
    }
    require(canonical == line, "noncanonical schema declaration");
    if (words[0] == "family") {
      require(phase == 0 && words.size() == 3 && name(words[1]), "invalid family declaration");
      uint32_t version = number(words[2]);
      require(version > 0 && families.emplace(words[1], version).second, "duplicate or invalid family");
    } else if (words[0] == "type") {
      require(phase <= 1 && words.size() == 2 && name(words[1]), "invalid type declaration");
      phase = 1;
      schema.types.push_back(words[1]);
      require(types.emplace(words[1], schema.types.size()).second, "duplicate type");
    } else if (words[0] == "operation") {
      require(words.size() == 5 && name(words[1]) && name(words[2]) && name(words[3]), "invalid operation declaration");
      require(words[4] == "unknown" || words[4] == "returns" || words[4] == "diverges" || words[4] == "transfer", "invalid termination declaration");
      require(operations.insert(words[1]).second, "duplicate operation");
      phase = 2;
      Signature sig;
      sig.name = words[1]; sig.state = words[2]; sig.failure = words[3]; sig.termination = words[4];
      schema.operations.push_back(std::move(sig));
      fieldNames = {}; lastMode = 0; control = false;
    } else if (words[0] == "control") {
      require(phase == 2 && !control && lastMode == 0 && words.size() == 4 && words[1] == "terminal", "unsupported structural control declaration");
      auto &sig = schema.operations.back();
      sig.terminal = true; sig.minimum = number(words[2]); sig.maximum = number(words[3]);
      require(sig.minimum <= sig.maximum, "reversed successor bounds");
      control = true;
    } else {
      require(phase == 2 && words.size() == 3 && name(words[1]), "invalid field declaration");
      unsigned mode = number(words[0]);
      require(mode >= 1 && mode <= 3 && mode >= lastMode, "invalid field mode/order");
      auto type = types.find(words[2]);
      require(type != types.end() && type->second >= 2, "unknown or void field type");
      require(fieldNames[mode - 1].insert(words[1]).second, "duplicate field");
      schema.operations.back().fields[mode - 1].push_back(type->second);
      lastMode = mode;
    }
  }
  require(families.count("core") && families.at("core") == 1 && schema.types.size() >= 2 &&
              schema.types[0] == "core.void" && schema.types[1] == "core.boolean", "unsupported core schema");
  if (families.count("crexx.g")) {
    require(families.at("crexx.g") == 1, "unsupported crexx.g family version");
    schema.typedG = true;
  }
  if (types.count("crexx.g.int64")) {
    require(schema.typedG, "crexx.g.int64 requires owning family v1");
    schema.int64Type = types.at("crexx.g.int64");
  }
  return schema;
}
struct Reader {
  const std::string &bytes;
  size_t cursor = 0;
  uint32_t u32() {
    require(bytes.size() - cursor >= 4, "truncated integer");
    uint32_t value = 0;
    for (unsigned i = 0; i < 4; ++i)
      value |= uint32_t(static_cast<unsigned char>(bytes[cursor++])) << (8 * i);
    return value;
  }
  std::string blob() {
    uint32_t length = u32();
    require(length <= bytes.size() - cursor, "truncated bytes");
    std::string result = bytes.substr(cursor, length);
    cursor += length;
    return result;
  }
};
void put32(std::string &out, uint32_t value) {
  for (unsigned i = 0; i < 4; ++i)
    out.push_back(static_cast<char>((value >> (8 * i)) & 255));
}
void putBlob(std::string &out, const std::string &bytes) {
  require(bytes.size() <= std::numeric_limits<uint32_t>::max(), "byte-pool extent exceeds u32");
  put32(out, static_cast<uint32_t>(bytes.size()));
  out += bytes;
}
uint64_t intBits(const std::string &bytes) {
  require(bytes.size() == 8, "int64 constant must contain eight bytes");
  uint64_t bits = 0;
  for (unsigned i = 0; i < 8; ++i)
    bits |= uint64_t(static_cast<unsigned char>(bytes[i])) << (8 * i);
  return bits;
}
} // namespace

uint32_t Table::count() const { return cells.size() / width; }
uint32_t Table::get(uint32_t row, uint32_t column) const {
  require(row > 0 && row <= count() && column > 0 && column <= width, "table reference outside bounds");
  return cells[(size_t(row) - 1) * width + column - 1];
}
uint32_t &Table::at(uint32_t row, uint32_t column) {
  require(row > 0 && row <= count() && column > 0 && column <= width, "table write outside bounds");
  return cells[(size_t(row) - 1) * width + column - 1];
}
const std::string &Image::bytes(uint32_t id) const {
  require(id > 0 && id <= pool.size(), "invalid byte-pool reference");
  return pool[id - 1];
}
const Signature &Image::signature(uint32_t opcode) const {
  require(opcode > 16 && opcode - 16 <= schema.operations.size(), "unsupported opcode");
  return schema.operations[opcode - 17];
}
std::string Image::foldKind(uint32_t opcode) const {
  if (opcode <= 16 || !schema.typedG) return {};
  const auto &sig = signature(opcode);
  std::string kind;
  if (sig.name == "crexx.g.iadd" || sig.name == "crexx.g.int64.add") kind = "add";
  if (sig.name == "crexx.g.int64.sub") kind = "sub";
  if (sig.name == "crexx.g.int64.mul") kind = "mul";
  if (kind.empty()) return {};
  uint32_t type = schema.int64Type;
  require(type && sig.fields[0] == std::vector<uint32_t>({type, type}) &&
              sig.fields[1] == std::vector<uint32_t>({type}) && sig.fields[2].empty() &&
              !sig.terminal && sig.state == "none" && sig.termination == "returns" &&
              sig.failure == (sig.name == "crexx.g.iadd" ? "overflow" : "arithmetic"),
          "unsupported checked-int operation contract");
  return kind;
}
Image Image::decode(const std::string &bits) {
  require(bits.size() <= byteLimit, "input exceeds 64 MiB prototype limit");
  Reader reader{bits};
  require(reader.u32() == 1380535372, "invalid magic");
  require(reader.u32() == 2, "prototype requires llir binary version 2");
  Image image;
  image.manifest = reader.blob();
  image.schema = parseSchema(image.manifest);
  constexpr uint32_t widths[13] = {6,4,12,4,4,1,1,2,6,2,4,3,1};
  uint64_t entries = 0;
  for (unsigned i = 0; i < 13; ++i) {
    uint32_t count = reader.u32(), width = reader.u32();
    require(width == widths[i], "unsupported table width");
    require(uint64_t(count) * width <= (bits.size() - reader.cursor) / 4, "truncated table");
    entries += count;
    require(entries <= entryLimit, "input exceeds 1,000,000-entry prototype limit");
    auto &table = image.tables[i];
    table.width = width;
    table.cells.reserve(size_t(count) * width);
    for (uint64_t j = 0; j < uint64_t(count) * width; ++j) table.cells.push_back(reader.u32());
  }
  uint32_t count = reader.u32();
  entries += count;
  require(entries <= entryLimit && count <= (bits.size() - reader.cursor) / 4, "invalid pool extent or entry limit");
  image.pool.reserve(count);
  for (uint32_t i = 0; i < count; ++i) image.pool.push_back(reader.blob());
  require(reader.cursor == bits.size(), "trailing bytes");
  image.verify();
  return image;
}

void Image::verify() const {
  const auto &fn = table(1), &blocks = table(2), &ops = table(3), &values = table(4),
             &slots = table(5), &operands = table(6), &edges = table(7), &constants = table(8),
             &origins = table(9), &sources = table(10), &attrs = table(11), &args = table(12), &parents = table(13);
  auto type = [&](uint32_t id, bool voidAllowed = false) {
    require(id >= (voidAllowed ? 1U : 2U) && id <= schema.types.size(), "invalid type reference");
  };
  auto span = [&](uint32_t start, uint32_t count, const Table &target) {
    // Empty operation ranges use count+1; arguments/attributes/origins use zero.
    require(start >= 1 && uint64_t(start) + count <= uint64_t(target.count()) + 1, "invalid row range");
  };
  auto unique = [&](std::vector<bool> &used, uint32_t id) {
    require(id > 0 && id < used.size() && !used[id], "shared or invalid owned row");
    used[id] = true;
  };
  auto complete = [&](const std::vector<bool> &used) {
    require(std::all_of(used.begin() + 1, used.end(), [](bool value) { return value; }), "orphan owned row");
  };
  std::vector<bool> usedOps(ops.count()+1), usedValues(values.count()+1), usedOperands(operands.count()+1),
      usedEdges(edges.count()+1), usedAttrs(attrs.count()+1), usedArgs(args.count()+1), usedParents(parents.count()+1);
  require(fn.count() > 0, "module has no functions");
  for (uint32_t i = 1; i <= sources.count(); ++i) {
    require(!bytes(sources.get(i,1)).empty(), "empty source identity");
    (void)bytes(sources.get(i,2));
  }
  for (uint32_t i = 1; i <= origins.count(); ++i) {
    uint32_t source = origins.get(i,1), first = origins.get(i,2), last = origins.get(i,3), kind = origins.get(i,4),
        start = origins.get(i,5), count = origins.get(i,6);
    require(source > 0 && source <= sources.count() && first <= last && kind >= 1 && kind <= 4, "invalid/recovered origin");
    require(last <= bytes(sources.get(source,2)).size(), "origin outside source extent");
    if (!count) require(start == 0, "nonzero empty contributor start");
    else {
      span(start,count,parents);
      for (uint32_t j = 0; j < count; ++j) {
        unique(usedParents,start+j);
        require(parents.get(start+j,1) > 0 && parents.get(start+j,1) < i, "invalid origin contributor order");
      }
    }
  }
  for (uint32_t i = 1; i <= constants.count(); ++i) {
    uint32_t id = constants.get(i,1);
    type(id);
    const auto &bits = bytes(constants.get(i,2));
    if (id == 2) require(bits.size() == 1 && static_cast<unsigned char>(bits[0]) <= 1, "invalid core Boolean constant");
    if (id == schema.int64Type) (void)intBits(bits);
    // Unknown codecs are deliberately not interpreted or executed. The owning
    // frontend's checked export and checked loadbinary remain the codec gates.
  }
  std::set<std::string> functionNames, exportNames;
  for (uint32_t f = 1; f <= fn.count(); ++f) {
    require(!bytes(fn.get(f,1)).empty() && functionNames.insert(bytes(fn.get(f,1))).second, "empty/duplicate function name");
    type(fn.get(f,2),true);
    uint32_t entry = fn.get(f,3), start = fn.get(f,4), count = fn.get(f,5), exportId = fn.get(f,6);
    require(entry > 0 && entry <= blocks.count() && blocks.get(entry,1) == f, "invalid function entry");
    if (exportId) require(!bytes(exportId).empty() && exportNames.insert(bytes(exportId)).second, "empty/duplicate export name");
    if (!count) require(!start, "nonzero empty argument start");
    else {
      span(start,count,args);
      for (uint32_t i = 0; i < count; ++i) {
        unique(usedArgs,start+i); type(args.get(start+i,2));
        require(args.get(start+i,1) == f && args.get(start+i,3) <= 1, "invalid argument signature");
      }
    }
  }
  std::set<std::pair<uint32_t,std::string>> slotNames, blockNames;
  for (uint32_t s = 1; s <= slots.count(); ++s) {
    uint32_t f = slots.get(s,1); type(slots.get(s,2));
    require(f && f <= fn.count() && !slots.get(s,4) && !bytes(slots.get(s,3)).empty() &&
                slotNames.emplace(f,bytes(slots.get(s,3))).second, "invalid/duplicate slot");
  }
  for (uint32_t b = 1; b <= blocks.count(); ++b) {
    uint32_t f = blocks.get(b,1), id = blocks.get(b,2), last = blocks.get(b,3);
    require(f && f <= fn.count() && id && id <= ops.count() && last && last <= ops.count() &&
                !bytes(blocks.get(b,4)).empty() && blockNames.emplace(f,bytes(blocks.get(b,4))).second, "invalid/duplicate block");
    while (id) {
      unique(usedOps,id);
      uint32_t opcode = ops.get(id,1), next = ops.get(id,3), ni = ops.get(id,5), nr = ops.get(id,7), ne = ops.get(id,9), aux = ops.get(id,12);
      require(ops.get(id,2) == b && ops.get(id,11) && ops.get(id,11) <= origins.count(), "invalid operation owner/origin");
      require((opcode >= 1 && opcode <= 10) || (opcode > 16 && opcode - 16 <= schema.operations.size()), "unknown opcode");
      span(ops.get(id,4),ni,operands); span(ops.get(id,6),nr,values); span(ops.get(id,8),ne,edges);
      auto inputType = [&](uint32_t i) { return values.get(operands.get(ops.get(id,4)+i,1),3); };
      auto resultType = [&](uint32_t i) { return values.get(ops.get(id,6)+i,3); };
      for (uint32_t i = 0; i < ni; ++i) {
        uint32_t row = ops.get(id,4)+i, v = operands.get(row,1); unique(usedOperands,row);
        require(v && v <= values.count(), "invalid operand value");
        uint32_t def = values.get(v,1);
        require(def && def < id && usedOps[def] && ops.get(def,2) == b, "operand not defined earlier in same block");
      }
      for (uint32_t i = 0; i < nr; ++i) {
        uint32_t v = ops.get(id,6)+i; unique(usedValues,v); type(values.get(v,3));
        require(values.get(v,1) == id && values.get(v,2) == i+1 && !values.get(v,4), "invalid result definition");
      }
      for (uint32_t i = 0; i < ne; ++i) {
        uint32_t row = ops.get(id,8)+i, target = edges.get(row,1); unique(usedEdges,row);
        require(target && target <= blocks.count() && blocks.get(target,1) == f, "invalid/cross-function successor");
      }
      bool terminal = (opcode >= 5 && opcode <= 7) || opcode == 10;
      if (opcode <= 10) {
        require(!ops.get(id,10), "core operation has attributes");
        if (opcode >= 5 && opcode <= 7) require(!aux, "nonzero control auxiliary field");
        if (opcode == 10) require(!aux, "nonzero protect auxiliary field");
        switch (opcode) {
        case 1:
          require(!ni && nr == 1 && !ne && aux && aux <= constants.count(), "invalid constant operation");
          require(resultType(0) == constants.get(aux,1), "constant type mismatch"); break;
        case 2: case 8: case 9: {
          require(ni == (opcode == 9 ? 1U : 0U) && nr == 1 && !ne && aux && aux <= fn.get(f,5), "invalid argument operation");
          uint32_t formal = fn.get(f,4)+aux-1;
          require(resultType(0) == (opcode == 8 ? 2U : args.get(formal,2)), "argument type mismatch");
          if (opcode == 2) require(!args.get(formal,3), "required load of optional argument");
          if (opcode == 9) require(args.get(formal,3) && inputType(0) == resultType(0), "invalid optional fallback");
          break;
        }
        case 3: case 4:
          require(ni == (opcode == 4 ? 1U : 0U) && nr == (opcode == 3 ? 1U : 0U) && !ne && aux && aux <= slots.count(), "invalid slot operation");
          require(slots.get(aux,1) == f && slots.get(aux,2) == (opcode == 3 ? resultType(0) : inputType(0)), "slot owner/type mismatch"); break;
        case 5: require(!ni && !nr && ne == 1, "invalid jump"); break;
        case 6: require(ni == 1 && !nr && ne == 2 && inputType(0) == 2, "invalid Boolean branch"); break;
        case 7:
          require(!nr && !ne && ni == (fn.get(f,2) == 1 ? 0U : 1U), "return arity mismatch");
          if (ni) require(inputType(0) == fn.get(f,2), "return type mismatch"); break;
        case 10: require(!ni && !nr && ne == 2, "invalid protect ports"); break;
        default: fail("unsupported core opcode");
        }
      } else {
        const auto &sig = signature(opcode); terminal = sig.terminal;
        require(!aux && ni == sig.fields[0].size() && nr == sig.fields[1].size() && ne >= sig.minimum && ne <= sig.maximum, "extension arity/control mismatch");
        for (uint32_t i = 0; i < ni; ++i) require(inputType(i) == sig.fields[0][i], "extension input type mismatch");
        for (uint32_t i = 0; i < nr; ++i) require(resultType(i) == sig.fields[1][i], "extension result type mismatch");
        uint32_t start = ops.get(id,10), count = sig.fields[2].size();
        if (!count) require(!start, "nonzero empty attribute start");
        else {
          span(start,count,attrs);
          for (uint32_t i = 0; i < count; ++i) {
            uint32_t row = start+i, c = attrs.get(row,4); unique(usedAttrs,row);
            require(attrs.get(row,1) == id && attrs.get(row,2) == i+1 && c && c <= constants.count() &&
                        attrs.get(row,3) == sig.fields[2][i] && constants.get(c,1) == sig.fields[2][i], "invalid extension attribute");
          }
        }
        (void)foldKind(opcode); // Reject conflicting contracts before optimisation.
      }
      require(terminal ? (!next && id == last) : (next && id != last), "invalid block terminator/order");
      id = next;
    }
  }
  complete(usedOps); complete(usedValues); complete(usedOperands); complete(usedEdges);
  complete(usedAttrs); complete(usedArgs); complete(usedParents);
}

std::string Image::encode() const {
  std::string out;
  put32(out,1380535372); put32(out,2); putBlob(out,manifest);
  uint64_t entries = pool.size();
  for (const auto &table : tables) {
    entries += table.count();
    require(entries <= entryLimit, "output exceeds prototype entry limit");
    put32(out,table.count()); put32(out,table.width);
    for (uint32_t value : table.cells) put32(out,value);
  }
  put32(out,pool.size());
  for (const auto &item : pool) putBlob(out,item);
  require(out.size() <= byteLimit, "output exceeds prototype byte limit");
  return out;
}

mlir::OwningOpRef<mlir::ModuleOp> importImage(mlir::MLIRContext &context,
                                           const Image &image,
                                           const std::string &wireImage) {
  mlir::OpBuilder builder(&context);
  auto loc = builder.getUnknownLoc();
  auto moduleOwner = mlir::OwningOpRef<mlir::ModuleOp>(mlir::ModuleOp::create(loc));
  auto module = *moduleOwner;
  module->setAttr("rxir.llir_image", builder.getStringAttr(wireImage));
  module->setAttr("rxir.schema_manifest",builder.getStringAttr(image.manifest));
  module->setAttr("rxir.scope",builder.getStringAttr("llir-v2; checked crexx.g v1 int64 add/sub/mul; opaque ordered anchors"));
  const auto &blocks = image.table(2), &ops = image.table(3), &values = image.table(4), &inputs = image.table(6), &constants = image.table(8);
  auto nativeType = [&](uint32_t type) -> mlir::Type {
    if (type == image.schema.int64Type) return builder.getI64Type();
    return mlir::OpaqueType::get(builder.getStringAttr("rxir"),image.schema.types.at(type-1));
  };
  auto operation = [&](llvm::StringRef name, llvm::ArrayRef<mlir::Value> operands,
                       llvm::ArrayRef<mlir::Type> results, uint32_t row) {
    mlir::OperationState state(loc,name);
    state.addOperands(operands); state.addTypes(results);
    state.addAttribute("llir_operation",builder.getI64IntegerAttr(row));
    state.addAttribute("llir_origin",builder.getI64IntegerAttr(ops.get(row,11)));
    return builder.create(state);
  };
  for (uint32_t b = 1; b <= blocks.count(); ++b) {
    builder.setInsertionPointToEnd(module.getBody());
    mlir::OperationState blockState(loc,BlockOp::getOperationName());
    blockState.addAttribute("llir_block",builder.getI64IntegerAttr(b));
    blockState.addAttribute("llir_function",builder.getI64IntegerAttr(blocks.get(b,1)));
    blockState.addRegion();
    auto *scope = builder.create(blockState);
    auto *body = new mlir::Block;
    scope->getRegion(0).push_back(body);
    builder.setInsertionPointToEnd(body);
    std::unordered_map<uint32_t,mlir::Value> defined, slots;
    for (uint32_t row = blocks.get(b,2); row; row = ops.get(row,3)) {
      uint32_t opcode = ops.get(row,1), count = ops.get(row,7), firstResult = ops.get(row,6), aux = ops.get(row,12);
      std::vector<mlir::Value> operands;
      std::vector<mlir::Type> resultTypes;
      for (uint32_t i = 0; i < ops.get(row,5); ++i)
        operands.push_back(defined.at(inputs.get(ops.get(row,4)+i,1)));
      for (uint32_t i = 0; i < count; ++i) resultTypes.push_back(nativeType(values.get(firstResult+i,3)));
      const auto kind = image.foldKind(opcode);
      if (opcode == 1 && values.get(firstResult,3) == image.schema.int64Type) {
        auto *literal = operation(ConstantOp::getOperationName(),{},resultTypes,row);
        literal->setAttr("value",builder.getIntegerAttr(builder.getI64Type(),llvm::APInt(64,intBits(image.bytes(constants.get(aux,2))))));
        defined.emplace(firstResult,literal->getResult(0));
      } else if (!kind.empty()) {
        auto *arithmetic = operation(CheckedIntOp::getOperationName(),operands,resultTypes,row);
        arithmetic->setAttr("kind",builder.getStringAttr(kind));
        auto result = arithmetic->getResult(0);
        defined.emplace(firstResult,result);
        operation(RecordOp::getOperationName(),{result},{},row);
        // A retained failure can run a handler before continuation. Import does
        // not guess whether the later canonicalizer will prove this op safe.
        slots.clear();
      } else {
        auto *anchor = operation(AnchorOp::getOperationName(),operands,resultTypes,row);
        for (uint32_t i = 0; i < count; ++i) defined.emplace(firstResult+i,anchor->getResult(i));
        if (opcode == 4 && operands[0].getType().isInteger(64)) {
          slots[aux] = operands[0];
        } else if (opcode == 3 && resultTypes[0].isInteger(64)) {
          auto known = slots.find(aux);
          if (known != slots.end()) defined[firstResult] = known->second;
        } else {
          // Protect, all C operations, calls, I/O and every unknown effect pin
          // existing operations and end the local slot-constant window.
          slots.clear();
        }
      }
    }
  }
  require(mlir::succeeded(mlir::verify(module)), "native MLIR import verification failed");
  return moduleOwner;
}

uint64_t exportFolds(mlir::ModuleOp module, Image &image) {
  require(module->getAttrOfType<mlir::StringAttr>("rxir.schema_manifest").getValue() == image.manifest,
          "native pipeline changed schema manifest");
  auto &ops = image.table(3);
  std::set<uint32_t> folded;
  module.walk([&](RecordOp record) {
    auto constant = record.getOperand().getDefiningOp<ConstantOp>();
    if (!constant) return;
    uint32_t row = record->getAttrOfType<mlir::IntegerAttr>("llir_operation").getInt();
    require(!image.foldKind(ops.get(row,1)).empty(), "export record has no admitted checked operation");
    auto value = constant->getAttrOfType<mlir::IntegerAttr>("value");
    require(value && value.getValue().getBitWidth() == 64 && folded.insert(row).second, "invalid/duplicate folded record");
    std::string bits;
    uint64_t integer = value.getValue().getZExtValue();
    for (unsigned i = 0; i < 8; ++i) bits.push_back(static_cast<char>((integer >> (8*i)) & 255));
    image.pool.push_back(std::move(bits));
    auto &constants = image.table(8);
    constants.cells.push_back(image.schema.int64Type);
    constants.cells.push_back(image.pool.size());
    ops.at(row,1) = 1;
    ops.at(row,5) = 0;
    ops.at(row,12) = constants.count();
  });
  if (folded.empty()) return 0;
  Table operands; operands.width = 1;
  const auto &old = image.table(6);
  for (uint32_t row = 1; row <= ops.count(); ++row) {
    uint32_t start = ops.get(row,4), count = ops.get(row,5);
    ops.at(row,4) = operands.count()+1;
    for (uint32_t i = 0; i < count; ++i) operands.cells.push_back(old.get(start+i,1));
  }
  image.table(6) = std::move(operands);
  image.verify();
  return folded.size();
}

} // namespace crexx::rxir
