#pragma once
#include <cstdlib>
#include <type_traits>

namespace gaia {
	namespace core {
		//! Process-wide arena with a stable address, including during static destruction.
		//! At exit, done() releases cached pages and switches the arena to immediate reclamation.
		//! Older static owners can still allocate and release blocks after that callback.
		//! The arena itself has no destructor to race with these calls.
		//!
		//! \warning The instance is thread-local, not process-wide. Each thread owns its own object,
		//!          so allocation arenas built on dyn_singleton (SmallBlockAllocator, ChunkAllocator,
		//!          PagedAllocator) can be used by independent Worlds concurrently without a process-wide
		//!          lock. This does not make structural mutation of one World thread-safe; a World and
		//!          its allocations must remain on the owning thread.
		template <typename T>
		class dyn_singleton final {
			T m_obj{};

			dyn_singleton() {
				static_assert(std::is_trivially_destructible_v<T>, "Arena cleanup belongs in done()");
				if (std::atexit([] { get().done(); }) != 0)
					m_obj.done();
			}

		public:
			//! Returns the calling thread's singleton object.
			//! \return Reference to the singleton instance.
			static T& get() noexcept {
<<<<<<< HEAD
				thread_local dyn_singleton<T> singleton;
				return singleton.m_obj;
=======
				thread_local dyn_singleton<T> singleton;
				return *singleton.m_obj;
>>>>>>> 34cf2534 (fix(mem): use thread-local allocation arenas)
			}

			dyn_singleton(dyn_singleton&& world) = delete;
			dyn_singleton(const dyn_singleton& world) = delete;
			dyn_singleton& operator=(dyn_singleton&&) = delete;
			dyn_singleton& operator=(const dyn_singleton&) = delete;
		};
	} // namespace core
} // namespace gaia
