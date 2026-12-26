## Runs the vehicles module's tests (godot/vehicles/tests/test_*.gd) inside the lead's runner.
extends RefCounted


static func run(t) -> void:
	load("res://tests/test_building.gd")._run_dir(t, "res://vehicles/tests/")
