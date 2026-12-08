// Copyright © 2025 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#include <windows.h>
#include <CKPE.SafeWrite.h>
#include <array>

namespace CKPE
{
	// rel32 operands only reach +/-2 GiB from the next instruction.
	template<std::size_t N>
	[[nodiscard]] static bool BuildRel32(std::uintptr_t from, std::uintptr_t to, const std::uint8_t (&opcode)[N],
		std::array<std::uint8_t, N + 4>& insn) noexcept(true)
	{
		auto diff = (std::int64_t)(to - (from + insn.size()));
		if ((diff < INT32_MIN) || (diff > INT32_MAX))
			return false;

		auto rel = (std::int32_t)diff;
		memcpy(insn.data(), opcode, N);
		memcpy(insn.data() + N, &rel, sizeof(rel));
		return true;
	}

	void SafeWrite::Write(std::uintptr_t address, const std::uint8_t* data, std::size_t size) noexcept(true)
	{
		if (!address || !data || !size) return;

		DWORD d = 0;
		if (!VirtualProtect((LPVOID)address, (SIZE_T)size, PAGE_EXECUTE_READWRITE, &d))
			return;
		memcpy((void*)address, (const void*)data, size);
		VirtualProtect((LPVOID)address, (SIZE_T)size, d, &d);
		FlushInstructionCache(GetCurrentProcess(), (LPVOID)address, (SIZE_T)size);
	}

	void SafeWrite::Write(std::uintptr_t address, std::initializer_list<std::uint8_t> data) noexcept(true)
	{
		Write(address, data.begin(), data.size());
	}

	void SafeWrite::WriteSet(std::uintptr_t address, std::uint8_t value, std::size_t size) noexcept(true)
	{
		if (!address || !size) return;

		DWORD d = 0;
		if (!VirtualProtect((LPVOID)address, (SIZE_T)size, PAGE_EXECUTE_READWRITE, &d))
			return;
		memset((void*)address, value, size);
		VirtualProtect((LPVOID)address, (SIZE_T)size, d, &d);
		FlushInstructionCache(GetCurrentProcess(), (LPVOID)address, (SIZE_T)size);
	}

	void SafeWrite::WriteNop(std::uintptr_t address, std::size_t size) noexcept(true)
	{
		WriteSet(address, 0x90, size);
	}

	void SafeWrite::WriteStringRef(std::uintptr_t address, const char* new_str) noexcept(true)
	{
		if (!address || !new_str) return;
		Write(address, (std::uint8_t*)&new_str, (std::uint32_t)sizeof(new_str));
	}

	void SafeWrite::WriteJump(std::uintptr_t rav_from, std::uintptr_t rav_to) noexcept(true)
	{
		std::array<std::uint8_t, 5> insn;
		if (rav_from && rav_to && BuildRel32(rav_from, rav_to, { 0xE9 }, insn))
			Write(rav_from, insn.data(), insn.size());
	}

	void SafeWrite::WriteCall(std::uintptr_t rav_from, std::uintptr_t rav_to) noexcept(true)
	{
		std::array<std::uint8_t, 5> insn;
		if (rav_from && rav_to && BuildRel32(rav_from, rav_to, { 0xE8 }, insn))
			Write(rav_from, insn.data(), insn.size());
	}

	void SafeWrite::WriteMovFromRax(std::uintptr_t rav_from, std::uintptr_t rav_to) noexcept(true)
	{
		std::array<std::uint8_t, 7> insn;
		if (rav_from && rav_to && BuildRel32(rav_from, rav_to, { 0x48, 0x89, 0x05 }, insn))
			Write(rav_from, insn.data(), insn.size());
	}

	ScopeSafeWrite::ScopeSafeWrite(std::uintptr_t target, std::uintptr_t size) noexcept(true) :
		_target(target), _size(size)
	{
		_init = (bool)VirtualProtect((LPVOID)target, (SIZE_T)size, PAGE_EXECUTE_READWRITE, (PDWORD)&_of);
	}

	ScopeSafeWrite::~ScopeSafeWrite() noexcept(true)
	{
		if (_init)
		{
			VirtualProtect((LPVOID)_target, (SIZE_T)_size, _of, (PDWORD)&_of);
			FlushInstructionCache(GetCurrentProcess(), (LPVOID)_target, (SIZE_T)_size);
			_init = false;
		}
	}

	bool ScopeSafeWrite::Contain(std::uintptr_t address, std::size_t size) const noexcept(true)
	{
		if (!_init) return false;
		return (_target <= address) && (address <= (_target + _size)) &&
			(size <= ((_target + _size) - address));
	}

	void ScopeSafeWrite::Write(std::uintptr_t address, const std::uint8_t* data, std::size_t size) const noexcept(true)
	{
		if (Contain(address, size))
			memcpy((void*)address, (const void*)data, size);
	}

	void ScopeSafeWrite::Write(std::uintptr_t address, std::initializer_list<std::uint8_t> data) const noexcept(true)
	{
		Write(address, data.begin(), data.size());
	}

	void ScopeSafeWrite::WriteSet(std::uintptr_t address, std::uint8_t value, std::size_t size) const noexcept(true)
	{
		if (Contain(address, size))
			memset((void*)address, value, size);
	}

	void ScopeSafeWrite::WriteNop(std::uintptr_t address, std::size_t size) const noexcept(true)
	{
		WriteSet(address, 0x90, size);
	}

	void ScopeSafeWrite::WriteStringRef(std::uintptr_t address, const char* new_str) const noexcept(true)
	{
		if (Contain(address, sizeof(new_str)))
			Write(address, (std::uint8_t*)&new_str, sizeof(std::uintptr_t));
	}

	void ScopeSafeWrite::WriteJump(std::uintptr_t rav_from, std::uintptr_t rav_to) const noexcept(true)
	{
		std::array<std::uint8_t, 5> insn;
		if (BuildRel32(rav_from, rav_to, { 0xE9 }, insn))
			Write(rav_from, insn.data(), insn.size());
	}

	void ScopeSafeWrite::WriteCall(std::uintptr_t rav_from, std::uintptr_t rav_to) const noexcept(true)
	{
		std::array<std::uint8_t, 5> insn;
		if (BuildRel32(rav_from, rav_to, { 0xE8 }, insn))
			Write(rav_from, insn.data(), insn.size());
	}

	void ScopeSafeWrite::WriteMovFromRax(std::uintptr_t rav_from, std::uintptr_t rav_to) const noexcept(true)
	{
		std::array<std::uint8_t, 7> insn;
		if (BuildRel32(rav_from, rav_to, { 0x48, 0x89, 0x05 }, insn))
			Write(rav_from, insn.data(), insn.size());
	}
}