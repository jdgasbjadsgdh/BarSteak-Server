#pragma once

// The Elite Graveyard's rooms (localserver/maps/egy_run: scene.py EgyRunPack,
// generator.py EgyModuleGenerator + EgyConnectionComposer, arrivals.py, and
// hulk_mid/scene.py HulkMidPack.rolled_objects for the mid room), for the
// full-run port (research/docs/FULL_RUN_NATIVE_PORT.md,
// research/docs/EGY_RUN_CPP_PORT.md). Read from sc_reference.zip, as the
// worker reads EGY (ReferenceRunBridge.NEWER_REFERENCE).

#include "fullrun_run.h"

namespace fullrun {
namespace egy {

// EgyRunPack(): the native room library, the published connection recipes
// and module pool, and the mid's trap pack
std::unique_ptr<Pack> make_pack(std::shared_ptr<Archive> archive, std::string *error);

} // namespace egy
} // namespace fullrun
