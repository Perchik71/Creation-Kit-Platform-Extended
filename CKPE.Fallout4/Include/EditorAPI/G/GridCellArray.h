#pragma once

#include <EditorAPI/G/GridArray.h>
#include <EditorAPI/IDs.h>
#include <CKPE.Common.Relocation.h>

namespace CKPE
{
	namespace Fallout4
	{
		namespace EditorAPI
		{
			class TESObjectCELL;

			struct GridCell
			{
				// members
				TESObjectCELL* cell;  // 00
			};
			static_assert(sizeof(GridCell) == 0x8);

			class GridCellArray :
				public GridArray  // 00
			{
			public:
				static constexpr auto RTTI{ IDs::RTTI::GridCellArray };
				static constexpr auto VTABLE{ IDs::VTABLE::GridCellArray };

				~GridCellArray() override;  // 00

				// override
				void KillAll() override;                                                                                         // 02
				bool SetCenter(std::int32_t a_x, std::int32_t a_y) override;                                                     // 03
				void Detach(std::uint32_t a_x, std::uint32_t a_y) override;                                                      // 05
				void ClearItem(std::uint32_t a_x, std::uint32_t a_y) override;                                                   // 06
				void MoveItem(std::uint32_t a_fromX, std::uint32_t a_fromY, std::uint32_t a_toX, std::uint32_t a_toY) override;  // 07
				void SwapItem(std::uint32_t a_fromX, std::uint32_t a_fromY, std::uint32_t a_toX, std::uint32_t a_toY) override;  // 08

				GridCell* Get(std::uint32_t a_x, std::uint32_t a_y) const
				{
					using func_t = decltype(&GridCellArray::Get);
					static Common::Relocation<func_t> func{ IDs::GridCellArray::Get };
					return func(this, a_x, a_y);
				}

				TESObjectCELL* GetCell(const std::uint32_t a_x, const std::uint32_t a_y) const noexcept
				{
					return Get(a_x, a_y)->cell;
				};

				// members
				GridCell* gridCell;                       // 0x18 - (memory allocated using 0x8 * numGrids * numGrids)
				char pad20[0x10];	
			};
			static_assert(sizeof(GridCellArray) == 0x30);
		}
	}
}