class_name ItemState
extends RefCounted

const SCHEMA_VERSION: int = 1
# JSON numbers are doubles. Restrict integers to the exact common range.
const MAX_EXACT_INTEGER: int = 9007199254740991
const _FIELDS: Array[String] = [
    "schema_version", "definition_id", "quantity", "durability", "upgrades"]

# Per-instance data only. Resolve definition_id through the registry.
var definition_id: StringName = &""
var quantity: int = 1
var durability: float = 1.0
var upgrades: Array[StringName] = []

func to_save_data() -> Dictionary:
    var saved_upgrades: Array[String] = []
    for upgrade_id in upgrades:
        saved_upgrades.append(String(upgrade_id))
    return {
        "schema_version": SCHEMA_VERSION,
        "definition_id": String(definition_id),
        "quantity": quantity,
        "durability": durability,
        "upgrades": saved_upgrades,
    }

# Result: {error: Error, state: ItemState|null, message: String, raw_record: Variant}.
# Failure never discards the raw record, including fields this version cannot read.
static func from_save_data(record: Variant, registry: EntityRegistry) -> Dictionary:
    var raw_record: Variant = _copy_record(record)
    if registry == null:
        return _failure(ERR_INVALID_PARAMETER, "Registry is required", raw_record)
    if not record is Dictionary:
        return _failure(ERR_INVALID_DATA, "Item record must be a Dictionary", raw_record)
    if not record.has("schema_version") or not _is_exact_integer(record["schema_version"]):
        return _failure(ERR_INVALID_DATA, "Invalid schema_version", raw_record)
    if int(record["schema_version"]) != SCHEMA_VERSION:
        return _failure(ERR_UNAVAILABLE, "Unsupported item schema version", raw_record)
    for field in _FIELDS:
        if not record.has(field):
            return _failure(ERR_INVALID_DATA, "Missing field: %s" % field, raw_record)
    # Reject future fields rather than silently dropping them on re-save.
    for field in record:
        if not field is String or not _FIELDS.has(field):
            return _failure(ERR_INVALID_DATA, "Unknown field in item record", raw_record)
    if not record["definition_id"] is String or record["definition_id"].is_empty():
        return _failure(ERR_INVALID_DATA, "Invalid definition_id", raw_record)
    var entity_id := StringName(record["definition_id"])
    if registry.get_entity(entity_id) == null:
        return _failure(ERR_DOES_NOT_EXIST, "Unknown definition ID", raw_record)
    if registry.get_item(entity_id) == null:
        return _failure(ERR_INVALID_DATA, "Definition is not an item", raw_record)
    if not _is_exact_integer(record["quantity"]) or record["quantity"] < 1:
        return _failure(ERR_INVALID_DATA, "Quantity must be a positive exact integer", raw_record)
    var saved_durability: Variant = record["durability"]
    if not _is_number(saved_durability) or not is_finite(float(saved_durability)):
        return _failure(ERR_INVALID_DATA, "Durability must be finite", raw_record)
    if saved_durability < 0.0 or saved_durability > 1.0:
        return _failure(ERR_INVALID_DATA, "Durability must be in [0, 1]", raw_record)
    if not record["upgrades"] is Array:
        return _failure(ERR_INVALID_DATA, "Upgrades must be an Array", raw_record)
    for upgrade in record["upgrades"]:
        if not upgrade is String or upgrade.is_empty():
            return _failure(ERR_INVALID_DATA, "Upgrade ID must be a nonempty string", raw_record)
    var state := ItemState.new()
    state.definition_id = entity_id
    state.quantity = int(record["quantity"])
    state.durability = float(saved_durability)
    for upgrade in record["upgrades"]:
        state.upgrades.append(StringName(upgrade))
    return {"error": OK, "state": state, "message": "", "raw_record": raw_record}

static func _is_number(value: Variant) -> bool:
    return typeof(value) == TYPE_INT or typeof(value) == TYPE_FLOAT

static func _is_exact_integer(value: Variant) -> bool:
    if not _is_number(value):
        return false
    if typeof(value) == TYPE_INT:
        return value >= -MAX_EXACT_INTEGER and value <= MAX_EXACT_INTEGER
    return is_finite(value) and abs(value) <= MAX_EXACT_INTEGER and floor(value) == value

static func _copy_record(record: Variant) -> Variant:
    if record is Dictionary or record is Array:
        return record.duplicate(true)
    return record

static func _failure(code: Error, message: String, raw_record: Variant) -> Dictionary:
    return {"error": code, "state": null, "message": message, "raw_record": raw_record}
