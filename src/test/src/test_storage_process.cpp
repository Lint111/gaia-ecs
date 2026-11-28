#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
	bool checkArenaExit = false;

	//! This object is initialized before including Gaia so its destructor checks the result after Gaia's cleanup.
	struct ArenaExitCheck {
		~ArenaExitCheck();
	} arenaExitCheck;
} // namespace

#include <gaia.h>

namespace {
	struct LateAllocation {};

	ArenaExitCheck::~ArenaExitCheck() {
		if (!checkArenaExit)
			return;
		const auto live = gaia::mem::detail::ArenaTestHooks::live();
		if (live.arenas != 0 || live.bytes != 0) {
			std::fprintf(stderr, "The late arena retained storage after shutdown.\n");
			std::abort();
		}
	}

	//! First uses this allocator category after the main thread's TLS cleanup has run.
	struct LateAllocationOwner {
		~LateAllocationOwner() {
			if (!checkArenaExit)
				return;
			auto& allocator = gaia::mem::PagedAllocator<LateAllocation, 64>::get();
			allocator.free(allocator.alloc(0));
		}
	} lateAllocationOwner;
} // namespace

int main(int argc, char** argv) {
#if GAIA_COMPILER_MSVC
	_set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif
	if (argc != 2)
		return 2;
	if (std::strcmp(argv[1], "arena-exit") == 0) {
		checkArenaExit = true;
		return 0;
	}
	if (std::strcmp(argv[1], "oversized-row") != 0)
		return 2;

	gaia::ecs::World world;
	gaia::ecs::ComponentDesc desc;
	desc.name = "WideFirst";
	desc.size = 40000;
	desc.alig = 1;
	const auto first = world.add(desc).entity;
	desc.name = "WideSecond";
	const auto second = world.add(desc).entity;
	const auto entity = world.add();
	auto builder = world.build(entity);
	builder.add(first);
	builder.add(second);
	return 0;
}
