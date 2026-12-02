// Copyright © 2026 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#include <EditorAPI/IDs.h>
#include <EditorAPI/N/NiAVObject.h>
#include <EditorAPI/T/TESModel.h>
#include <EditorAPI/T/TESObjectREFR.h>
#include <CKPE.Common.Relocation.h>
#include <CKPE.Fallout4.VersionLists.h>
#include <Patches/CKPE.Fallout4.Patch.Console.h>
#include <Patches/CKPE.Fallout4.Patch.FixCrashUnnamedNode.h>

namespace CKPE
{
	namespace Fallout4
	{
		namespace Patch
		{
			FixCrashUnnamedNode::FixCrashUnnamedNode() : Common::Patch()
			{
				SetName("Fixed crash on unnamed node");
			}

			bool FixCrashUnnamedNode::HasOption() const noexcept(true)
			{
				return false;
			}

			const char* FixCrashUnnamedNode::GetOptionName() const noexcept(true)
			{
				return nullptr;
			}

			bool FixCrashUnnamedNode::HasDependencies() const noexcept(true)
			{
				return false;
			}

			std::vector<std::string> FixCrashUnnamedNode::GetDependencies() const noexcept(true)
			{
				return {};
			}

			bool FixCrashUnnamedNode::DoQuery() const noexcept(true)
			{
				return VersionLists::GetEditorVersion() <= VersionLists::EDITOR_FALLOUT_C4_LAST;
			}

			bool FixCrashUnnamedNode::DoActive(Common::RelocatorDB::PatchDB* db) noexcept(true)
			{
				using namespace Common;

				// The snap toggles search child node names for "ConnectMarkParent".
				// The CK passes nullptr to that search for an unnamed node.
				// lea rcx, [rbx+10h] -> mov rcx, rbx: pass the child node, not its name member.
				Relocation(EditorAPI::IDs::BGSRenderWindowUtils::DetachConnectMarkNodes, Offset{ 0x8E, 0xCB })
					.Write({ 0x48, 0x8B, 0xCB, NOP });
				Relocation(EditorAPI::IDs::BGSRenderWindowUtils::DetachConnectMarkNodes, Offset{ 0x92, 0xCF })
					.WriteCall(&GetNodeName);

				return true;
			}

			const char* FixCrashUnnamedNode::GetNodeName(const EditorAPI::NiAPI::NiAVObject* a_node) noexcept(true)
			{
				const auto name = a_node->GetName();
				if (!*name)
					ReportUnnamedNode(a_node);

				return name;
			}

			void FixCrashUnnamedNode::ReportUnnamedNode(const EditorAPI::NiAPI::NiAVObject* a_node) noexcept(true)
			{
				using namespace EditorAPI;

				const auto parent = a_node->GetParent();
				const auto parentName = parent ? parent->GetName() : "";

				// The nearest ancestor with a form pointer holds the reference.
				auto node = a_node;
				while (node && !node->GetFormRef())
					node = node->GetParent();

				if (!node)
				{
					_CONSOLE("MODEL: Unnamed node under \"%s\". No reference found.", parentName);
					return;
				}

				auto ref = static_cast<const Forms::TESObjectREFR*>(node->GetFormRef());
				char refInfo[256]{};
				reinterpret_cast<const Forms::TESForm*>(ref)->DebugInfo(refInfo, sizeof(refInfo));

				const auto base = ref->GetParent();
				const char* modelName = "";
				char baseInfo[256]{};
				if (base)
				{
					base->DebugInfo(baseInfo, sizeof(baseInfo));
					if (auto model = reinterpret_cast<const TESModel*>(
						_DYNAMIC_CAST(base, 0, "class TESForm", "class TESModel")))
						modelName = model->modelName.c_str();
				}

				_CONSOLE("MODEL: Unnamed node under \"%s\", mesh \"%s\". Ref: %s. Base: %s",
					parentName, modelName, refInfo, baseInfo);
			}
		}
	}
}
