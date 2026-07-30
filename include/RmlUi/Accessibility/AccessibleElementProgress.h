#pragma once

#include "AccessibleElementAdapter.h"

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic push
	#pragma GCC diagnostic ignored "-Wshadow"
#endif

#include <RmlUi/Core/Elements/ElementProgress.h>

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic pop
#endif

namespace Rml {

class AccessibleElementProgress : public AccessibleElementAdapter<ElementProgress> {
public:
	RMLUI_RTTI_DefineWithParent(AccessibleElementProgress, AccessibleElementAdapter<ElementProgress>)

	explicit AccessibleElementProgress(const String& element_tag);
	~AccessibleElementProgress() override;

protected:
	void OnAttributeChange(const ElementAttributes& changed_attributes) override;
};

} // namespace Rml
