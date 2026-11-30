#pragma once

// Callable dispatch for lane MB's native classes, in both builds.
//
// A native class that hands one of its own methods on as a Callable (the
// script's hooks, such as LabHardPhaseSchedule.map_event) uses
// mb::method_callable: godot-cpp's callable_mp in Godot, and in
// native/standalone (BARSTEAK_STANDALONE: compat has no callable_mp) compat's
// Callable over a C++ function, which compat's Callable::call dispatches.
// Hooks a script sets stay Callables of the script's.

#include <godot_cpp/variant/callable.hpp>
#include <godot_cpp/variant/variant.hpp>

namespace mb {

// self->method(argument) as a Callable of one argument
template <class T, class R, class A>
godot::Callable method_callable(T *self, R (T::*method)(A)) {
	return godot::Callable([self, method](const godot::Variant **args, int count) -> godot::Variant {
		return (self->*method)(count > 0 ? *args[0] : godot::Variant());
	});
}

} // namespace mb
