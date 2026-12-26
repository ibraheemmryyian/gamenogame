extends Node3D
## Cars, the module root. The web game's cars are abandoned wrecks: parked where worldgen left them, resting on
## their wheels, solid to walk into, and searchable (hold E). There is no driving in the web build, so there is
## none here yet; see vehicles/README.md. Searching sends interact {kind: "car", id} to the server.
##
## The building module's use prompt finds cars through the "interactables" group (target() and use()).

const Cars := preload("res://vehicles/cars.gd")

var cars


func _ready() -> void:
	var W = get_node_or_null("/root/World")
	if W == null or not W.loaded:
		push_error("Cars need the World autoload with map data: run  node tools/export-world.mjs  and start from godot/project.godot."); return
	cars = Cars.new(); cars.name = "Cars"; add_child(cars)
	cars.net = get_node_or_null("/root/Net")
	cars.build(W.height_at)
	add_to_group("interactables")


func target(eye: Vector3, cam: Vector3, dir: Vector3, player: Vector3, clear := Callable()) -> Dictionary:
	return cars.target(eye, cam, dir, player, clear) if cars != null else {}


func use(t: Dictionary) -> void:
	if t.get("kind") != "car": return
	var b = get_tree().get_first_node_in_group("building")
	if b != null and b.yard != null: b.yard.send("interact", {"kind": "car", "id": t.id}) # no server: the practice yard answers
	else: cars.search(int(t.id))
