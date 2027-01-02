// Copyright © 2026 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#include <CKPE.Utils.h>
#include <CKPE.Detours.h>
#include <CKPE.Patterns.h>
#include <CKPE.Application.h>
#include <CKPE.Common.Interface.h>
#include <CKPE.Starfield.VersionLists.h>
#include <Patches/CKPE.Starfield.Patch.PreviewCollisionGeometry.h>

namespace CKPE
{
	namespace Starfield
	{
		namespace Patch
		{
			std::uintptr_t pointer_PreviewCollisionGeometry_sub = 0;
			std::uintptr_t pointer_PreviewCollisionGeometry_target = 0;
			std::uintptr_t pointer_PreviewCollisionGeometry_state = 0;
			std::uint32_t offset_PreviewCollisionGeometry_loading = 0;

			PreviewCollisionGeometry::PreviewCollisionGeometry() : Common::Patch()
			{
				SetName("Preview Collision Geometry");
			}

			bool PreviewCollisionGeometry::HasOption() const noexcept(true)
			{
				return false;
			}

			const char* PreviewCollisionGeometry::GetOptionName() const noexcept(true)
			{
				return nullptr;
			}

			bool PreviewCollisionGeometry::HasDependencies() const noexcept(true)
			{
				return false;
			}

			std::vector<std::string> PreviewCollisionGeometry::GetDependencies() const noexcept(true)
			{
				return {};
			}

			TEnum<Common::Patch::Method> PreviewCollisionGeometry::GetMethods() const noexcept(true)
			{
				return Common::Patch::Method::kUseSignature;
			}

			bool PreviewCollisionGeometry::DoQuery() const noexcept(true)
			{
				if (VersionLists::GetEditorVersion() < VersionLists::EDITOR_STARFIELD_1_14_70_0)
					return false;

				auto Section = Application::GetSingleton()->GetSegment(Segment::text);

				// PreviewWidget, the "Toggle Collision Geometry" action has been triggered
				auto Handler = Patterns::FindsByMask(Section.GetAddress(), Section.GetSize(),
					"48 89 5C 24 08 57 48 83 EC 20 48 83 B9 ? ? ? ? 00 0F B6 FA 48 8B D9 74 1D 48 8B 0D ? ? ? ? E8 ? ? ? ? "
					"40 3A C7 74 0C 48 8B 0D ? ? ? ? E8 ? ? ? ? 48 8B 8B ? ? ? ? 40 0F B6 D7");
				if (Handler.size() != 1)
					return false;

				// PreviewWidget, loading of the saved settings
				auto Loading = Patterns::FindsByMask(Section.GetAddress(), Section.GetSize(),
					"4C 8B F1 33 F6 89 75 78 C6 81 ? ? ? ? 01 45 33 C9 44 8D 46 01 48 8D 15 ? ? ? ? 48 8D 4C 24 30 "
					"FF 15 ? ? ? ? 90 B2 20 48 8D 4D 70 FF 15 ? ? ? ? 4D 8D 86");
				if (Loading.size() != 1)
					return false;

				// movzx eax, byte ptr ds:[rip + rel32]; retn;
				auto getter = Detours::ResolveThunk(Detours::BranchTarget(Handler[0] + 0x21));
				auto code = reinterpret_cast<const std::uint8_t*>(getter);
				if (!code || (code[0] != 0x0F) || (code[1] != 0xB6) || (code[2] != 0x05) || (code[7] != 0xC3))
					return false;

				pointer_PreviewCollisionGeometry_target = Handler[0];
				pointer_PreviewCollisionGeometry_state = getter + 7 + *reinterpret_cast<const std::int32_t*>(getter + 3);
				offset_PreviewCollisionGeometry_loading = *reinterpret_cast<const std::uint32_t*>(Loading[0] + 0xA);

				return true;
			}

			bool PreviewCollisionGeometry::DoActive([[maybe_unused]] Common::RelocatorDB::PatchDB* db) noexcept(true)
			{
				pointer_PreviewCollisionGeometry_sub = Detours::DetourJump(pointer_PreviewCollisionGeometry_target,
					(std::uintptr_t)&sub);

				return true;
			}

			void PreviewCollisionGeometry::sub(std::uintptr_t widget, bool checked) noexcept(true)
			{
				// The collision geometry is shared by the preview and the render window.
				// When a window with a preview opens, it restores this button from the saved settings,
				// and that switches the whole scene in the render window, like F4 does.
				// So while the settings are loading, only show the current state.
				if (*reinterpret_cast<bool*>(widget + offset_PreviewCollisionGeometry_loading))
					checked = *reinterpret_cast<bool*>(pointer_PreviewCollisionGeometry_state);

				fast_call<void>(pointer_PreviewCollisionGeometry_sub, widget, checked);
			}
		}
	}
}