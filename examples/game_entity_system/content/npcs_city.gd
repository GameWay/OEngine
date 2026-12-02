class_name NpcsCity
extends EntityContainer

func _init() -> void:
    category = &"npcs.city"

class Blacksmith extends NpcDesc:
    func _init() -> void:
        id = &"npc.city.blacksmith"
        display_name = "Кузнец"
        category = &"npcs.city"
        max_health = 200
        faction_id = &"city"

class Guard extends NpcDesc:
    func _init() -> void:
        id = &"npc.city.guard"
        display_name = "Стражник"
        category = &"npcs.city"
        max_health = 150
        faction_id = &"city"
