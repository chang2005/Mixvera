#pragma once

#include "mixvera/core/domain_types.hpp"
#include "mixvera/ui/media/source_provider.hpp"

#include <memory>

namespace mixvera::ui {

/// True for the input kinds implemented by live_providers.cpp rather than the
/// Qt Multimedia / capture providers in source_providers.cpp.
bool isLiveProviderKind(core::InputKind kind);

/// Builds an NDI, stream/SRT, DVD, PowerPoint, virtual set, browser or replay
/// provider. Returns nullptr for every other input kind.
std::unique_ptr<SourceProvider> createLiveProvider(const core::InputDescriptor& input);

} // namespace mixvera::ui
