class_name ItemDesc
extends EntityDesc

var damage: int = 0
var price: int = 0
var weight: float = 0.0

# A hit may affect the target, but must not mutate this shared definition.
func on_hit(_target: EntityEffectTarget) -> void:
    pass
