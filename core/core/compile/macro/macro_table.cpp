#include "core/compile/macro/macro_table.hpp"
#include <algorithm>

bool pepp::tc::MacroDefinition::accepts(std::size_t count) const {
  if (count > parameters.size()) return false;
  return std::all_of(parameters.begin() + count, parameters.end(),
                     [](const Parameter &parameter) { return parameter.default_value.has_value(); });
}

pepp::tc::MacroTable::MacroTable(std::shared_ptr<const MacroTable> parent) : _parent(parent), _macros() {}

std::shared_ptr<const pepp::tc::MacroDefinition>
pepp::tc::MacroTable::find_if(const std::string &name, SearchMode mode,
                              const std::function<bool(const MacroDefinition &)> &predicate) const {
  if (mode == SearchMode::Local || mode == SearchMode::LocalThenParent) {
    // A purge marker stands for every argument count, so it hides the parents' definitions of name. Definitions inserted
    // here after the purge still match, whatever the order of the records.
    bool purged = false;
    for (auto [it, end] = _macros.equal_range(name); it != end; ++it) {
      if (it->attributes.purged) purged = true;
      else if (predicate(*it->definition)) return it->definition;
    }
    if (purged) return nullptr;
  }
  if (mode == SearchMode::Parent || mode == SearchMode::LocalThenParent)
    return _parent ? _parent->find_if(name, SearchMode::LocalThenParent, predicate) : nullptr;
  return nullptr;
}

std::shared_ptr<const pepp::tc::MacroDefinition> pepp::tc::MacroTable::find(const std::string &name,
                                                                            SearchMode mode) const {
  return find_if(name, mode, [](const MacroDefinition &) { return true; });
}

std::shared_ptr<const pepp::tc::MacroDefinition> pepp::tc::MacroTable::find(const std::string &name, std::size_t count,
                                                                            SearchMode mode) const {
  if (auto exact = find_if(name, mode, [&](const MacroDefinition &md) { return md.parameters.size() == count; }))
    return exact;
  return find_if(name, mode, [&](const MacroDefinition &md) { return md.accepts(count); });
}

bool pepp::tc::MacroTable::contains(const std::string &name, SearchMode mode) const {
  return find(name, mode) != nullptr;
}

void pepp::tc::MacroTable::purge(const std::string &name) {
  std::erase_if(_macros, [&](const MacroRecord &record) { return record.definition->name == name; });
  const auto marker = std::make_shared<MacroDefinition>(MacroDefinition{name, {}});
  _macros.insert(MacroRecord{.definition = marker, .attributes = {.purged = true}});
}

bool pepp::tc::MacroTable::insert(std::shared_ptr<const MacroDefinition> definition, SearchMode mode,
                                  MacroAttributes attributes) {
  if (definition == nullptr) return false;
  const auto arity = definition->parameters.size();
  const auto same_arity = [&](const MacroDefinition &md) { return md.parameters.size() == arity; };
  if (find_if(definition->name, mode, same_arity)) return false;
  // Replace a local definition of the same arity. A purge marker is kept, since it still hides the parents' other
  // arities. Only a (TODO) variadic definition could replace the purge marker.
  std::erase_if(_macros, [&](const MacroRecord &record) {
    return record.definition->name == definition->name && !record.attributes.purged && same_arity(*record.definition);
  });
  _macros.insert(MacroRecord{.definition = definition, .attributes = std::move(attributes)});
  return true;
}
