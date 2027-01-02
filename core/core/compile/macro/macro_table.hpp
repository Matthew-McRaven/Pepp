#pragma once
#include <functional>
#include <memory>
#include <optional>
#include <ranges>
#include <string>
#include <unordered_set>
#include <vector>
#include "core/architectures.hpp"

namespace pepp::tc {

struct MacroDefinition {
  struct Parameter {
    std::string name;
    std::optional<std::string> default_value;
  };
  std::string name;
  std::vector<Parameter> parameters;
  std::string body;
  // If false, disable start/end comments on expansion even if the language would usually generate them.
  bool expansion_comments = true;
  // If false, an expansion's .IF / .ELSEIF / .ELSE / .ENDIF lines are hidden from listings.
  bool list_conditionals = true;

  // Returns true if this many arguments suffice, given the defaults of the trailing parameters.
  bool accepts(std::size_t count) const;
};

// Metadata for one definition, supplied by its inserter rather than its source (e.g., a book's macro file).
struct MacroAttributes {
  // NO_ARCH if the definition applies to any architecture.
  Architecture arch = Architecture::NO_ARCH;
  // Groups definitions for display (e.g., a book's macro family). Empty if uncategorized.
  std::string category;
  // If true, catalogs such as the help viewer omit the definition.
  bool hidden = false;
  // If true, the record is a tombstone left by purge. It matches every argument count, so the name is not searched in
  // parents. Local definitions inserted after the purge still match first.
  bool purged = false;
};

// A collection of macro definitions searchable by name and argument count, so a name may have one definition per arity
// (e.g., RISC-V's `call sym` and `call rd, sym`). A table can have a parent which can be searched on misses in
// this instance. This hierarchy allows for macro definitions to be reused across multiple assembly source files without
// additional reallocations. If a child table wishes to redefine a macro from the parent, it can insert a new
// definition with the same name and SearchMode::Local. If redefining an already-existing macro in this instance, pair a
// purge+insert(...,SearchMode::Local).
class MacroTable {
public:
  enum class SearchMode {
    Local,           // Operation only checks this table instance.
    LocalThenParent, // Operation checks this instance before ancestors.
  };
  struct MacroRecord {
    std::shared_ptr<const MacroDefinition> definition;
    MacroAttributes attributes;
  };
  explicit MacroTable(std::shared_ptr<const MacroTable> parent = nullptr);
  MacroTable(const MacroTable &) = delete;
  MacroTable &operator=(const MacroTable &) = delete;
  // True if any definition of name exists, whatever its arity.
  bool contains(const std::string &name, SearchMode mode = SearchMode::LocalThenParent) const;
  // Any definition of name, whatever its arity.
  std::shared_ptr<const MacroDefinition> find(const std::string &name,
                                              SearchMode mode = SearchMode::LocalThenParent) const;
  // The definition of name for an instantiation with count arguments. One declaring exactly count parameters is
  // preferred over one which reaches count by omitting arguments for parameters with defaults.
  std::shared_ptr<const MacroDefinition> find(const std::string &name, std::size_t count,
                                              SearchMode mode = SearchMode::LocalThenParent) const;
  // Remove all definitions of name from this table without affecting the (const) parents.
  // Inserts a marker matching every argument count, which prevents LocalThenParent from recursing into the parent.
  // Definitions inserted afterwards are found before the marker.
  // Existing macros instantiations will continue to use their existing MacroDefinition after a purge.
  void purge(const std::string &name);

  // If a macro of the same name and number of parameters exists in the given search path that is not purged, return
  // false. Otherwise, the macro is inserted into this table and returns true.
  // To overwrite a macro definition from a parent, insert with SearchMode::Local.
  // To replace an existing definition in this table, purge(name)+insert(...,SearchMode::Local).
  bool insert(std::shared_ptr<const MacroDefinition> definition, SearchMode mode = SearchMode::LocalThenParent,
              MacroAttributes attributes = {});
  // Returns a view of the records inserted into this instance, in no particular order. Omits purged markers and the
  // parents' records. Inserting or purging invalidates the view.
  auto records() const {
    return _macros | std::views::filter([](const MacroRecord &record) { return !record.attributes.purged; });
  }

private:
  // The first definition of name in the search path which satisfies predicate. A purged name hides its definitions in
  // the parents.
  std::shared_ptr<const MacroDefinition> find_if(const std::string &name, SearchMode mode,
                                                 const std::function<bool(const MacroDefinition &)> &predicate) const;

  struct Hash {
    using is_transparent = void;
    size_t operator()(const std::shared_ptr<const MacroDefinition> &md) const {
      return std::hash<std::string>{}(md->name);
    }
    size_t operator()(const MacroRecord &md) const { return std::hash<std::string>{}(md.definition->name); }
    size_t operator()(std::string_view sv) const { return std::hash<std::string_view>{}(sv); }
  };
  struct Equals {
    using is_transparent = void;
    bool operator()(const MacroRecord &a, std::string_view b) const { return a.definition->name == b; }
    bool operator()(std::string_view a, const MacroRecord &b) const { return a == b.definition->name; }
    bool operator()(const MacroRecord &a, const MacroRecord &b) const {
      return a.definition->name == b.definition->name;
    }
  };
  std::shared_ptr<const MacroTable> _parent = nullptr;
  std::unordered_multiset<MacroRecord, Hash, Equals> _macros;
};
} // namespace pepp::tc
