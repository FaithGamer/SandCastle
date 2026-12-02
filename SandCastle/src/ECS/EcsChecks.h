#pragma once
// Engine-private: the ECS checks behind Entity::CheckMutation and Entity::Create/Destroy (SC_ECS_CHECKS builds).
#ifdef SC_ECS_CHECKS
#include <source_location>

namespace SandCastle::EcsChecks
{
	/// @brief Stop when `what` runs off the main thread or while an EcsReader job is live. The call site is `at`
	/// when known (line != 0), else `caller`, a return address resolved through the debug symbols.
	void Check(const char* what, const std::source_location* at, void* caller);
}
#endif
