#pragma once

#include <cstdint>
#include <vector>

namespace Rml {

class AccessibilityBridge;
class Element;
struct AccessibilityRelation;

using AccessibilityNodeId = std::uint64_t;

enum class AccessibilityDirtyFlag : std::uint8_t {
	None = 0,
	Semantics = 1 << 0,
	Geometry = 1 << 1,
	Children = 1 << 2,
	Subtree = 1 << 3,
};

constexpr AccessibilityDirtyFlag operator|(AccessibilityDirtyFlag lhs, AccessibilityDirtyFlag rhs)
{
	return AccessibilityDirtyFlag(std::uint8_t(lhs) | std::uint8_t(rhs));
}

constexpr AccessibilityDirtyFlag& operator|=(AccessibilityDirtyFlag& lhs, AccessibilityDirtyFlag rhs)
{
	lhs = lhs | rhs;
	return lhs;
}

constexpr bool HasAnyAccessibilityDirtyFlag(AccessibilityDirtyFlag value, AccessibilityDirtyFlag flags)
{
	return (std::uint8_t(value) & std::uint8_t(flags)) != 0;
}

class ElementAccessibilityState {
public:
	explicit ElementAccessibilityState(Element& owner_element);
	~ElementAccessibilityState();

	ElementAccessibilityState(const ElementAccessibilityState&) = delete;
	ElementAccessibilityState& operator=(const ElementAccessibilityState&) = delete;

	AccessibilityNodeId GetNodeId() const { return node_id; }
	AccessibilityBridge* GetBridge() const { return bridge; }

	void MarkDirty(AccessibilityDirtyFlag flags);
	void InvalidateRadioGroupMembership();
	void OnChildAdd(Element* child);
	void OnChildRemove(Element* child);

private:
	friend class AccessibilityBridge;

	struct DirtyLink {
		ElementAccessibilityState** previous_next = nullptr;
		ElementAccessibilityState* next = nullptr;
	};

	Element& element;
	AccessibilityBridge* bridge = nullptr;
	AccessibilityNodeId node_id = 0;
	std::vector<AccessibilityNodeId> text_run_node_ids;
	AccessibilityDirtyFlag dirty_flags = AccessibilityDirtyFlag::None;
	DirtyLink dirty_link;
	AccessibilityRelation* relations_head = nullptr;
	AccessibilityRelation** relations_tail_next = &relations_head;
};

ElementAccessibilityState* GetElementAccessibilityState(Element* element);
const ElementAccessibilityState* GetElementAccessibilityState(const Element* element);

} // namespace Rml
