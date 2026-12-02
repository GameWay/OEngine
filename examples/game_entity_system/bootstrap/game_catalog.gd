class_name GameCatalog
extends RefCounted

# Rebuild is deterministic and replaces the whole catalog atomically.
# Each call constructs exactly one shared description per definition.
static func initialize(registry: EntityRegistry) -> Error:
    if registry == null:
        return ERR_INVALID_PARAMETER
    return registry.replace_catalog([
        {"definition": ItemsSwords.RustySword.new(), "source": {
            "path": "res://content/items_swords.gd", "class": "ItemsSwords.RustySword"}},
        {"definition": ItemsSwords.SteelSword.new(), "source": {
            "path": "res://content/items_swords.gd", "class": "ItemsSwords.SteelSword"}},
        {"definition": ItemsSwords.FireSword.new(), "source": {
            "path": "res://content/items_swords.gd", "class": "ItemsSwords.FireSword"}},
        {"definition": NpcsCity.Blacksmith.new(), "source": {
            "path": "res://content/npcs_city.gd", "class": "NpcsCity.Blacksmith"}},
        {"definition": NpcsCity.Guard.new(), "source": {
            "path": "res://content/npcs_city.gd", "class": "NpcsCity.Guard"}},
    ])
