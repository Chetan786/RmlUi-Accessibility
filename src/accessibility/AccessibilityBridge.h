#pragma once

#include "AccessibleElement.h"

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic push
	#pragma GCC diagnostic ignored "-Wshadow"
#endif

#include <RmlUi/Core/ElementInstancer.h>
#include <RmlUi/Core/ObserverPtr.h>

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic pop
#endif

#include <vector>

namespace Rml {

class AccessibilityBridge {
public:
	AccessibilityBridge();
	~AccessibilityBridge();

	AccessibilityBridge(const AccessibilityBridge&) = delete;
	AccessibilityBridge& operator=(const AccessibilityBridge&) = delete;

	void AttachDocument(ElementDocument& document);
	void Update();

private:
	friend class ElementAccessibilityState;

	struct DebugNode {
		AccessibilityNodeId id = 0;
		String role;
		String name;
		std::vector<AccessibilityNodeId> children;
	};

	void BindSubtree(Element& element);
	void UnbindSubtree(Element& element);
	void BindElement(ElementAccessibilityState& state);
	void UnbindElement(ElementAccessibilityState& state);
	void QueueDirtyElement(ElementAccessibilityState& state, AccessibilityDirtyFlag dirty_flags);
	void RemoveDirtyElement(ElementAccessibilityState& state);

	void BuildDebugTree();
	AccessibilityNodeId BuildDebugNode(Element& element);
	void AppendDebugChildren(Element& element, std::size_t parent_node_index);
	String GetAccessibilityRole(const Element& element) const;
	String GetAccessibleName(const Element& element) const;
	void AppendAccessibleText(const Element& element, const Element* name_root, String& text) const;
	void LogDebugTree() const;

	ElementInstancerGeneric<AccessibleElement> element_instancer;
	ElementInstancerGeneric<AccessibleElementDocument> document_instancer;
	ObserverPtr<Element> document;
	ElementAccessibilityState* dirty_head = nullptr;
	AccessibilityNodeId next_node_id = 1;
	std::vector<DebugNode> debug_nodes;
};

} // namespace Rml
