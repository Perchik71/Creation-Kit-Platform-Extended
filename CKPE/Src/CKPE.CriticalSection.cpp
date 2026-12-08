// Copyright © 2025 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#include <windows.h>
#include <CKPE.CriticalSection.h>

namespace CKPE
{
	CriticalSection::CriticalSection() noexcept(true)
	{
		_handle = new CRITICAL_SECTION;
		if (_handle)
			InitializeCriticalSection((PCRITICAL_SECTION)_handle);
	}

	CriticalSection::~CriticalSection() noexcept(true)
	{
		if (_handle)
		{
			DeleteCriticalSection((PCRITICAL_SECTION)_handle);
			delete (PCRITICAL_SECTION)_handle;
			_handle = nullptr;
		}
	}

	bool CriticalSection::TryLock() const noexcept(true)
	{
		return (_handle) ? TryEnterCriticalSection((PCRITICAL_SECTION)_handle) : true;
	}

	void CriticalSection::Lock() const noexcept(true)
	{
		if (_handle)
			EnterCriticalSection((PCRITICAL_SECTION)_handle);
	}

	void CriticalSection::Unlock() const noexcept(true)
	{
		if (_handle)
			LeaveCriticalSection((PCRITICAL_SECTION)_handle);
	}

	ScopeCriticalSection::ScopeCriticalSection(const CriticalSection& section) noexcept(true) :
		_section(&section)
	{
		_section->Lock();
	}

	ScopeCriticalSection::~ScopeCriticalSection() noexcept(true)
	{
		_section->Unlock();
	}

	DualCriticalSectionGuard::DualCriticalSectionGuard(CriticalSection& a, CriticalSection& b) noexcept(true)
	{
		if (&a == &b)
		{
			_first = &a;
			_first->Lock();
		}
		else if (&a < &b)
		{
			_first = &a;
			_second = &b;
			_first->Lock();
			_second->Lock();
		}
		else
		{
			_first = &b;
			_second = &a;
			_first->Lock();
			_second->Lock();
		}
	}

	DualCriticalSectionGuard::~DualCriticalSectionGuard() noexcept(true)
	{
		if (_second) _second->Unlock();
		if (_first) _first->Unlock();
	}
}