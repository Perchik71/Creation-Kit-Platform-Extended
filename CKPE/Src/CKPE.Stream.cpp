// Copyright © 2025 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#include <windows.h>
#include <CKPE.Stream.h>
#include <CKPE.PathUtils.h>
#include <CKPE.StringUtils.h>
#include <CKPE.Exception.h>
#include <cstdarg>
#include <memory>
#include <algorithm>
#include <limits>

namespace CKPE
{
	static std::uint64_t SeekCaret(std::uint64_t caret, std::uint64_t size, std::int64_t offset,
		Stream::OffsetStream flag) noexcept(true)
	{
		std::uint64_t base = 0;
		switch (flag)
		{
		case Stream::ofBegin:
			break;
		case Stream::ofCurrent:
			base = caret;
			break;
		case Stream::ofEnd:
			base = size;
			break;
		default:
			return caret;
		}

		if (offset >= 0)
			return base + (std::uint64_t)offset;

		// Negating in unsigned space keeps INT64_MIN well-defined.
		auto back = 0ull - (std::uint64_t)offset;
		return (back > base) ? 0 : (base - back);
	}

	static std::uint32_t ReadAtCaret(const void* data, std::uint64_t size, std::uint64_t& caret,
		void* buf, std::uint32_t count) noexcept(true)
	{
		if (!data || !buf || !count || (caret >= size))
			return 0;

		auto n = (std::uint32_t)std::min<std::uint64_t>(count, size - caret);
		memcpy(buf, static_cast<const char*>(data) + caret, n);
		caret += n;
		return n;
	}

	template<typename T, typename AllocateT>
	static std::uint32_t WriteAtCaret(T*& data, std::uint64_t& size, std::uint64_t& caret,
		const void* buf, std::uint32_t count, AllocateT&& allocate) noexcept(true)
	{
		if (!buf || !count || (caret > ((std::numeric_limits<std::uint64_t>::max)() - count)))
			return 0;

		if ((caret + count) > size)
		{
			auto prevSize = size;
			if (!allocate(caret + count))
				return 0;

			// Seeking past EOF leaves a gap that must not expose stale heap bytes.
			if (caret > prevSize)
				memset(reinterpret_cast<char*>(data) + prevSize, 0, caret - prevSize);
		}

		memcpy(reinterpret_cast<char*>(data) + caret, buf, count);
		caret += count;
		return count;
	}

	std::uint64_t Stream::CopyFrom(Stream& stream, std::uint64_t count) noexcept(true)
	{
		if (this == &stream)
			return 0;

		DualCriticalSectionGuard guard{ _section, stream._section };

		constexpr static std::uint32_t BUF_SIZE = 1024 * 64;

		std::uint64_t dw64Pos = 0;
		std::uint64_t dw64Size = count;
		std::uint32_t dwBuf = BUF_SIZE;

		if (!count)
		{
			dw64Size = stream.GetSize();
			stream.SetPosition(0);
		}

		auto szBuf = std::make_unique<unsigned char[]>(BUF_SIZE);

		do
		{
			dwBuf = (dw64Size - dw64Pos) > BUF_SIZE ? BUF_SIZE : (std::uint32_t)(dw64Size - dw64Pos);
			auto numread = stream.Read(szBuf.get(), dwBuf);
			dw64Pos += numread;
			if (!numread) break;
			if (Write(szBuf.get(), numread) != numread) break;
			if (numread != dwBuf) break;
		} while (dw64Pos < dw64Size);

		return dw64Pos;
	}

	std::uint32_t FileStream::Read(void* buf, std::uint32_t size) const noexcept(true)
	{
		ScopeCriticalSection guard{ _section };
		return (std::uint32_t)fread(buf, 1, size, _Handle);
	}

	std::uint32_t FileStream::Write(const void* buf, std::uint32_t size) noexcept(true)
	{
		ScopeCriticalSection guard{ _section };
		return (std::uint32_t)fwrite(buf, 1, size, _Handle);
	}

	std::uint64_t FileStream::Offset(std::int64_t offset, OffsetStream flag) noexcept(true)
	{
		ScopeCriticalSection guard{ _section };
		_fseeki64(_Handle, offset, flag);
		return _ftelli64(_Handle);
	}

	std::uint64_t FileStream::GetSize() const noexcept(true)
	{
		ScopeCriticalSection guard{ _section };
		auto _This = const_cast<FileStream*>(this);
		auto safep = _This->Offset(0);
		auto size = _This->Offset(0, Stream::ofEnd);
		_This->Offset(safep, Stream::ofBegin);
		return size;
	}

	std::wstring FileStream::GetFileName() const noexcept(true)
	{
		ScopeCriticalSection guard{ _section };
		return _FileName ? *_FileName : L"";
	}

	void FileStream::Flush() const noexcept(true)
	{
		ScopeCriticalSection guard{ _section };
		if (_Handle)
			fflush(_Handle);
	}

	bool FileStream::Eof() const noexcept(true)
	{
		ScopeCriticalSection guard{ _section };
		return _Handle ? (feof(_Handle) != 0) : false;
	}

	FileStream::FileStream(const std::string& fname, FileOpen _open, FileMode _mode) :
		FileStream(StringUtils::Utf8ToUtf16(fname), _open, _mode)
	{}

	FileStream::FileStream(const std::wstring& fname, FileOpen _open, FileMode _mode) : Stream()
	{
		int right = _SH_DENYNO;
		std::wstring m;
		
		switch (_open)
		{
		case CKPE::FileStream::fmOpenRead:
			m = L"r";
			m += _mode == FileMode::fmBinary ? L"b" : L"t";
			right = _SH_DENYWR;
			break;
		case CKPE::FileStream::fmOpenReadWrite:
			m = L"r";
			m += _mode == FileMode::fmBinary ? L"b" : L"t";
			m += L"+";
			right = _SH_DENYRW;
			break;
		default:
			m = L"w";
			m += _mode == FileMode::fmBinary ? L"b" : L"t";
			m += L"+";
			right = _SH_DENYRW;
			break;
		}

		_Handle = _wfsopen(fname.c_str(), m.c_str(), right);
		if (!_Handle)
			throw SystemError(errno, "FileStream \"{}\"", StringUtils::Utf16ToWinCP(fname));

		_FileName = new std::wstring(fname);
	}

	FileStream::~FileStream() noexcept(true)
	{
		if (_Handle)
		{
			fflush(_Handle);
			fclose(_Handle);
			_Handle = nullptr;
		}

		if (_FileName)
		{
			delete _FileName;
			_FileName = nullptr;
		}
	}

	namespace
	{
		static std::string FormatV(const char* fmt, va_list ap) noexcept(true)
		{
			if (!fmt)
				return {};

			va_list ap_copy;
			va_copy(ap_copy, ap);
			const int len = _vscprintf(fmt, ap_copy);
			va_end(ap_copy);

			if (len <= 0)
				return {};

			std::string result(static_cast<std::size_t>(len), '\0');
			std::vsnprintf(result.data(), result.size() + 1, fmt, ap);
			return result;
		}

		static std::wstring FormatVW(const wchar_t* fmt, va_list ap) noexcept(true)
		{
			if (!fmt)
				return {};

			va_list ap_copy;
			va_copy(ap_copy, ap);
			const int len = _vscwprintf(fmt, ap_copy);
			va_end(ap_copy);

			if (len <= 0)
				return {};

			std::wstring result(static_cast<std::size_t>(len), L'\0');
			_vsnwprintf_s(result.data(), result.size() + 1, _TRUNCATE, fmt, ap);
			return result;
		}
	}

	void TextFileStream::WriteStr(const std::string& string) const noexcept(true)
	{
		ScopeCriticalSection guard{ _section };
		if (!_Handle || string.empty())
			return;

		fputs(string.c_str(), _Handle);
	}

	void TextFileStream::WriteLineStr(const std::string& string) const noexcept(true)
	{
		ScopeCriticalSection guard{ _section };
		if (!_Handle)
			return;

		if (!string.empty())
			fputs(string.c_str(), _Handle);
		fputc('\n', _Handle);
	}

	bool TextFileStream::ReadLine(char* string, std::uint32_t maxsize) const noexcept(true)
	{
		ScopeCriticalSection guard{ _section };
		if (!_Handle || !string || !maxsize)
			return false;

		return fgets(string, static_cast<int>(maxsize), _Handle) != nullptr;
	}

	void TextFileStream::WriteString(std::string_view formatted_string, ...) const noexcept(true)
	{
		if (formatted_string.empty())
			return;

		std::string fmt(formatted_string);
		va_list ap;
		va_start(ap, formatted_string);
		auto string_done = FormatV(fmt.c_str(), ap);
		va_end(ap);

		WriteStr(string_done);
	}

	void TextFileStream::WriteString(std::wstring_view formatted_string, ...) const noexcept(true)
	{
		if (formatted_string.empty())
			return;

		std::wstring fmt(formatted_string);
		va_list ap;
		va_start(ap, formatted_string);
		auto string_done = FormatVW(fmt.c_str(), ap);
		va_end(ap);

		if (!string_done.empty())
			WriteStr(StringUtils::Utf16ToUtf8(string_done));
	}

	void TextFileStream::WriteString(const char* formatted_string, ...) const noexcept(true)
	{
		if (!formatted_string)
			return;

		va_list ap;
		va_start(ap, formatted_string);
		auto string_done = FormatV(formatted_string, ap);
		va_end(ap);

		WriteStr(string_done);
	}

	void TextFileStream::WriteString(const wchar_t* formatted_string, ...) const noexcept(true)
	{
		if (!formatted_string)
			return;

		va_list ap;
		va_start(ap, formatted_string);
		auto string_done = FormatVW(formatted_string, ap);
		va_end(ap);

		if (!string_done.empty())
			WriteStr(StringUtils::Utf16ToUtf8(string_done));
	}

	void TextFileStream::WriteLine(std::string_view formatted_string, ...) const noexcept(true)
	{
		std::string fmt(formatted_string);
		va_list ap;
		va_start(ap, formatted_string);
		auto string_done = FormatV(fmt.c_str(), ap);
		va_end(ap);

		WriteLineStr(string_done);
	}

	void TextFileStream::WriteLine(std::wstring_view formatted_string, ...) const noexcept(true)
	{
		std::wstring fmt(formatted_string);
		va_list ap;
		va_start(ap, formatted_string);
		auto string_done = FormatVW(fmt.c_str(), ap);
		va_end(ap);

		WriteLineStr(string_done.empty() ? std::string() : StringUtils::Utf16ToUtf8(string_done));
	}

	void TextFileStream::WriteLine(const char* formatted_string, ...) const noexcept(true)
	{
		va_list ap;
		va_start(ap, formatted_string);
		auto string_done = FormatV(formatted_string, ap);
		va_end(ap);

		WriteLineStr(string_done);
	}

	void TextFileStream::WriteLine(const wchar_t* formatted_string, ...) const noexcept(true)
	{
		va_list ap;
		va_start(ap, formatted_string);
		auto string_done = FormatVW(formatted_string, ap);
		va_end(ap);

		WriteLineStr(string_done.empty() ? std::string() : StringUtils::Utf16ToUtf8(string_done));
	}

	TextFileStream::TextFileStream(const std::string& fname, FileOpen _open) : 
		FileStream(fname, _open, FileMode::fmText)
	{}

	TextFileStream::TextFileStream(const std::wstring& fname, FileOpen _open) :
		FileStream(fname, _open, FileMode::fmText)
	{}

	std::uint32_t FileStream2::Read(void* buf, std::uint32_t size) const noexcept(true)
	{
		ScopeCriticalSection guard{ _section };
		if (_handle == INVALID_HANDLE_VALUE) return 0;
		DWORD dwReadBytes;
		if (!ReadFile(_handle, buf, static_cast<DWORD>(size), &dwReadBytes, nullptr))
			return 0;
		return static_cast<std::uint32_t>(dwReadBytes);
	}

	std::uint32_t FileStream2::Write(const void* buf, std::uint32_t size) noexcept(true)
	{
		ScopeCriticalSection guard{ _section };
		if (_handle == INVALID_HANDLE_VALUE) return 0;
		DWORD dwWriteBytes;
		if (!WriteFile(_handle, buf, static_cast<DWORD>(size), &dwWriteBytes, nullptr))
			return 0;
		return static_cast<std::uint32_t>(dwWriteBytes);
	}

	std::uint64_t FileStream2::Offset(std::int64_t offset, OffsetStream flag) noexcept(true)
	{
		ScopeCriticalSection guard{ _section };
		if (_handle == INVALID_HANDLE_VALUE) return 0;
		LARGE_INTEGER li1{ .QuadPart = offset };
		LARGE_INTEGER li2;

		if (SetFilePointerEx(_handle, li1, &li2, std::to_underlying(flag)))
			return li2.QuadPart;
		return 0;
	}

	std::uint64_t FileStream2::GetSize() const noexcept(true)
	{
		ScopeCriticalSection guard{ _section };
		LARGE_INTEGER size;
		if (!GetFileSizeEx(_handle, &size))
			return 0;
		return size.QuadPart;
	}

	std::wstring FileStream2::GetFileName() const noexcept(true)
	{
		ScopeCriticalSection guard{ _section };
		return _FileName ? *_FileName : std::wstring();
	}

	void FileStream2::Flush() const noexcept(true)
	{
		ScopeCriticalSection guard{ _section };
		if (_handle != INVALID_HANDLE_VALUE)
			FlushFileBuffers(_handle);
	}

	FileStream2::FileStream2(const std::string& fname, FileStream::FileOpen _open, bool UseCache) :
		FileStream2(StringUtils::Utf8ToUtf16(fname), _open, UseCache)
	{}

	FileStream2::FileStream2(const std::wstring& fname, FileStream::FileOpen _open, bool UseCache)
	{
		_handle = CreateFileW(
			fname.c_str(),
			(_open == FileStream::FileOpen::fmOpenRead) ? GENERIC_READ : (GENERIC_READ | GENERIC_WRITE),
			(_open == FileStream::FileOpen::fmOpenRead) ? FILE_SHARE_WRITE : 0,
			nullptr,
			(_open == FileStream::FileOpen::fmCreate) ? CREATE_ALWAYS : OPEN_EXISTING,
			UseCache ? FILE_FLAG_SEQUENTIAL_SCAN : 0,
			nullptr);
		if (_handle == INVALID_HANDLE_VALUE)
			throw SystemError(GetLastError(), "FileStream2_CreateFileW \"{}\"",
				StringUtils::Utf16ToWinCP(fname));

		_FileName = new std::wstring(fname);
	}

	FileStream2::~FileStream2() noexcept(true)
	{
		if (_handle != INVALID_HANDLE_VALUE)
		{
			CloseHandle(_handle);
			_handle = nullptr;
		}

		if (_FileName)
		{
			delete _FileName;
			_FileName = nullptr;
		}
	}

	bool MapFileStream::Remap() noexcept(true)
	{
		if (_handle_map)
		{
			CloseHandle(_handle_map);
			_handle_map = nullptr;
		}

		// CreateFileMappingW не поддерживает проецирование файлов размером 0 байт.
		if (_size == 0)
			return true;

		_handle_map = CreateFileMappingW(
			_handle,
			nullptr,
			_readOnly ? PAGE_READONLY : PAGE_READWRITE,
			0,
			0,
			nullptr);

		return _handle_map != nullptr;
	}


	std::uint32_t MapFileStream::Read(void* buf, std::uint32_t size) const noexcept(true)
	{
		ScopeCriticalSection guard{ _section };

		if (!buf || !size || !_handle_map || (_caret >= _size))
			return 0;

		size = (std::uint32_t)std::min<std::uint64_t>(size, _size - _caret);

		static const std::uint64_t granularity = []
			{
				SYSTEM_INFO info{};
				GetSystemInfo(&info);
				return info.dwAllocationGranularity;
			}();
		const auto delta = _caret % granularity;

		LARGE_INTEGER offset
		{
			.QuadPart = (LONGLONG)(_caret - delta)
		};

		auto Ptr = ::MapViewOfFileEx(_handle_map, FILE_MAP_READ, offset.HighPart, offset.LowPart,
			(SIZE_T)(delta + size), nullptr);
		if (!Ptr)
			return 0;

		memcpy(buf, static_cast<const char*>(Ptr) + delta, size);
		UnmapViewOfFile(Ptr);

		const_cast<MapFileStream*>(this)->_caret += size;
		return size;
	}

	std::uint32_t MapFileStream::Write(const void* buf, std::uint32_t size) noexcept(true)
	{
		ScopeCriticalSection guard{ _section };

		if (_readOnly || !buf || !size || (_handle == INVALID_HANDLE_VALUE))
			return 0;

		LARGE_INTEGER offset
		{
			.QuadPart = (LONGLONG)_caret
		};

		if (!SetFilePointerEx(_handle, offset, nullptr, FILE_BEGIN))
			return 0;

		DWORD dwWritten = 0;
		if (!WriteFile(_handle, buf, size, &dwWritten, nullptr) || !dwWritten)
			return 0;

		_caret += dwWritten;

		if (_caret > _size)
		{
			_size = _caret;
			// Пересоздаём объект проекции под новый размер файла, чтобы Read() мог читать дописанные данные
			Remap();
		}

		return static_cast<std::uint32_t>(dwWritten);
	}

	std::uint64_t MapFileStream::Offset(std::int64_t offset, OffsetStream flag) noexcept(true)
	{
		ScopeCriticalSection guard{ _section };
		_caret = SeekCaret(_caret, _size, offset, flag);
		return _caret;
	}

	std::uint64_t MapFileStream::GetSize() const noexcept(true)
	{
		ScopeCriticalSection guard{ _section };
		return _size;
	}

	std::wstring MapFileStream::GetFileName() const noexcept(true)
	{
		ScopeCriticalSection guard{ _section };
		return _FileName ? *_FileName : L"";
	}

	bool MapFileStream::Eof() const noexcept(true)
	{
		ScopeCriticalSection guard{ _section };
		return _caret >= _size;
	}

	MapFileStream::MapFileStream(const std::string& fname, FileStream::FileOpen _open, bool UseCache) :
		MapFileStream(StringUtils::Utf8ToUtf16(fname), _open, UseCache)
	{}

	MapFileStream::MapFileStream(const std::wstring& fname, FileStream::FileOpen _open, bool UseCache) : Stream()
	{
		_readOnly = (_open == FileStream::FileOpen::fmOpenRead);

		_handle = CreateFileW(
			fname.c_str(),
			_readOnly ? GENERIC_READ : (GENERIC_READ | GENERIC_WRITE),
			_readOnly ? FILE_SHARE_WRITE : 0,
			nullptr,
			(_open == FileStream::FileOpen::fmCreate) ? CREATE_ALWAYS : OPEN_EXISTING,
			UseCache ? FILE_FLAG_SEQUENTIAL_SCAN : 0,
			nullptr);
		if (_handle == INVALID_HANDLE_VALUE)
			throw SystemError(GetLastError(), "MapFileStream_CreateFileW \"{}\"",
				StringUtils::Utf16ToWinCP(fname));

		LARGE_INTEGER size;
		if (!GetFileSizeEx(_handle, &size))
		{
			CloseHandle(_handle);
			_handle = INVALID_HANDLE_VALUE;

			throw SystemError(GetLastError(), "MapFileStream_GetFileSizeEx \"{}\"",
				StringUtils::Utf16ToWinCP(fname));
		}
		_size = size.QuadPart;

		if (!Remap())
		{
			auto err = GetLastError();
			CloseHandle(_handle);
			_handle = INVALID_HANDLE_VALUE;

			throw SystemError(err, "MapFileStream_CreateFileMappingW \"{}\"",
				StringUtils::Utf16ToWinCP(fname));
		}

		_FileName = new std::wstring(fname);
	}

	MapFileStream::~MapFileStream() noexcept(true)
	{
		if (_FileName)
		{
			delete _FileName;
			_FileName = nullptr;
		}

		if (_handle_map)
		{
			CloseHandle(_handle_map);
			_handle_map = nullptr;
		}

		if (_handle != INVALID_HANDLE_VALUE)
		{
			CloseHandle(_handle);
			_handle = INVALID_HANDLE_VALUE;
		}
	}

	bool FileStreamIntf::LoadFromFile(const std::string& fname) noexcept(true)
	{
		return LoadFromFile(StringUtils::Utf8ToUtf16(fname));
	}

	bool FileStreamIntf::LoadFromFile(const std::wstring& fname) noexcept(true)
	{
		if (fname.empty() || !PathUtils::FileExists(fname))
			return false;

		FileStream stream(fname, FileStream::fmOpenRead);
		return LoadFromStream(stream);
	}

	bool FileStreamIntf::SaveToFile(const std::string& fname) const noexcept(true)
	{
		return SaveToFile(StringUtils::Utf8ToUtf16(fname));
	}

	bool FileStreamIntf::SaveToFile(const std::wstring& fname) const noexcept(true)
	{
		FileStream stream(fname, FileStream::fmCreate);
		return SaveToStream(stream);
	}

	bool MemoryStream::Allocate(std::uint64_t newsize) noexcept(true)
	{
		if (!newsize) return false;

		ScopeCriticalSection guard{ _section };

		auto newData = (std::uint8_t*)std::realloc(_data, newsize);
		if (!newData)
			return false;

		_data = newData;
		_size = newsize;
		if (_size < _caret)
			_caret = _size;

		return true;
	}

	void MemoryStream::Deallocate() noexcept(true)
	{
		ScopeCriticalSection guard{ _section };

		if (_data)
		{
			std::free(_data);

			_size = 0;
			_caret = 0;
			_data = nullptr;
		}
	}

	void MemoryStream::CopyFromOther(const MemoryStream& other) noexcept(true)
	{
		if (other._data && other._size && Allocate(other._size))
		{
			memcpy(_data, other._data, other._size);
			_caret = other._caret;
		}
		else
		{
			Deallocate();
		}
	}

	void MemoryStream::MoveFromOther(MemoryStream&& other) noexcept(true)
	{
		Deallocate();

		_data = other._data;
		_size = other._size;
		_caret = other._caret;

		other._data = nullptr;
		other._size = 0;
		other._caret = 0;
	}

	void MemoryStream::Set(const void* mem, std::uint64_t size) noexcept(true)
	{
		ScopeCriticalSection guard{ _section };
		if (mem && size && Allocate(size))
		{
			memcpy(_data, mem, size);
			_caret = 0;
		}
		else
		{
			Deallocate();
		}
	}

	std::uint32_t MemoryStream::Read(void* buf, std::uint32_t size) const noexcept(true)
	{
		ScopeCriticalSection guard{ _section };
		return ReadAtCaret(_data, _size, const_cast<MemoryStream*>(this)->_caret, buf, size);
	}

	std::uint32_t MemoryStream::Write(const void* buf, std::uint32_t size) noexcept(true)
	{
		ScopeCriticalSection guard{ _section };
		return WriteAtCaret(_data, _size, _caret, buf, size, [this](std::uint64_t n) { return Allocate(n); });
	}

	std::uint64_t MemoryStream::GetSize() const noexcept(true)
	{
		ScopeCriticalSection guard{ _section };
		return _size;
	}

	std::uint64_t MemoryStream::Offset(std::int64_t offset, OffsetStream flag) noexcept(true)
	{
		ScopeCriticalSection guard{ _section };
		_caret = SeekCaret(_caret, _size, offset, flag);
		return _caret;
	}

	void MemoryStream::SetSize(std::uint64_t newsize)
	{
		ScopeCriticalSection guard{ _section };

		if (!Allocate(newsize))
			RuntimeError("MemoryStream: Out of memory");
	}

	void MemoryStream::Clear() noexcept(true)
	{
		Deallocate();
	}

	bool MemoryStream::LoadFromStream(Stream& stream) noexcept(true)
	{
		Clear();
		Assign(stream);
		return true;
	}

	bool MemoryStream::SaveToStream(Stream& stream) const noexcept(true)
	{
		stream.Assign(*const_cast<MemoryStream*>(this));
		return true;
	}

	MemoryStream::MemoryStream(const void* mem, std::uint64_t size) noexcept(true) : Stream(), FileStreamIntf()
	{
		Set(mem, size);
	}

	MemoryStream::MemoryStream(Stream& Stream) noexcept(true) : Stream(), FileStreamIntf()
	{
		CopyFrom(Stream);
	}

	MemoryStream::MemoryStream(const MemoryStream& other) noexcept(true) : Stream(), FileStreamIntf()
	{
		ScopeCriticalSection guard{ other._section };
		CopyFromOther(other);
	}

	MemoryStream& MemoryStream::operator=(const MemoryStream& other) noexcept(true)
	{
		if (this != &other)
		{
			DualCriticalSectionGuard guard{ _section, other._section };
			CopyFromOther(other);
		}
		return *this;
	}

	MemoryStream::MemoryStream(MemoryStream&& other) noexcept(true) : Stream(), FileStreamIntf()
	{
		ScopeCriticalSection guard{ other._section };
		MoveFromOther(std::move(other));
	}

	MemoryStream& MemoryStream::operator=(MemoryStream&& other) noexcept(true)
	{
		if (this != &other)
		{
			DualCriticalSectionGuard guard{ _section, other._section };
			MoveFromOther(std::move(other));
		}
		return *this;
	}

	MemoryStream::~MemoryStream() noexcept(true)
	{
		Deallocate();
	}


	bool StringStream::Allocate(std::uint64_t newsize) noexcept(true)
	{
		if (!newsize) return false;

		ScopeCriticalSection guard{ _section };

		auto newData = (char*)std::realloc(_data, newsize + 1);
		if (!newData)
			return false;

		_data = newData;
		_data[newsize] = '\0';
		_size = newsize;
		if (_size < _caret)
			_caret = _size;

		return true;
	}

	void StringStream::Deallocate() noexcept(true)
	{
		ScopeCriticalSection guard{ _section };

		if (_data)
		{
			std::free(_data);

			_size = 0;
			_caret = 0;
			_data = nullptr;
		}
	}

	StringStream::StringStream(const char* str, std::size_t size) noexcept(true) : Stream(), FileStreamIntf()
	{
		Set(str, size);
	}

	StringStream::StringStream(Stream& Stream) noexcept(true) : Stream(), FileStreamIntf()
	{
		CopyFrom(Stream);
	}

	StringStream::StringStream(const StringStream& other) noexcept(true) : Stream(), FileStreamIntf()
	{
		ScopeCriticalSection guard{ other._section };
		CopyFromOther(other);
	}

	StringStream& StringStream::operator=(const StringStream& other) noexcept(true)
	{
		if (this != &other)
		{
			DualCriticalSectionGuard guard{ _section, other._section };
			CopyFromOther(other);
		}
		return *this;
	}

	StringStream::StringStream(StringStream&& other) noexcept(true) : Stream(), FileStreamIntf()
	{
		ScopeCriticalSection guard{ other._section };
		MoveFromOther(std::move(other));
	}

	StringStream& StringStream::operator=(StringStream&& other) noexcept(true)
	{
		if (this != &other)
		{
			DualCriticalSectionGuard guard{ _section, other._section };
			MoveFromOther(std::move(other));
		}
		return *this;
	}

	StringStream::~StringStream() noexcept(true)
	{
		Deallocate();
	}

	std::uint32_t StringStream::Read(void* buf, std::uint32_t size) const noexcept(true)
	{
		ScopeCriticalSection guard{ _section };
		return ReadAtCaret(_data, _size, const_cast<StringStream*>(this)->_caret, buf, size);
	}

	std::uint32_t StringStream::Write(const void* buf, std::uint32_t size) noexcept(true)
	{
		ScopeCriticalSection guard{ _section };
		return WriteAtCaret(_data, _size, _caret, buf, size, [this](std::uint64_t n) { return Allocate(n); });
	}

	std::uint32_t StringStream::ReadString(char* buf, std::uint32_t size) const noexcept(true)
	{
		if (!buf || !size) return 0;
		return Read(buf, size);
	}

	std::uint32_t StringStream::WriteString(const char* buf, std::uint32_t size) noexcept(true)
	{
		if (!buf || !size) return 0;
		return Write(buf, size);
	}

	std::uint64_t StringStream::GetSize() const noexcept(true)
	{
		ScopeCriticalSection guard{ _section };
		return _size;
	}

	std::uint64_t StringStream::Offset(std::int64_t offset, OffsetStream flag) noexcept(true)
	{
		ScopeCriticalSection guard{ _section };
		_caret = SeekCaret(_caret, _size, offset, flag);
		return _caret;
	}

	bool StringStream::LoadFromStream(Stream& stream) noexcept(true)
	{
		Clear();
		Assign(stream);
		return true;
	}

	bool StringStream::SaveToStream(Stream& stream) const noexcept(true)
	{
		stream.Assign(*const_cast<StringStream*>(this));
		return true;
	}

	void StringStream::CopyFromOther(const StringStream& other) noexcept(true)
	{
		if (other._data && other._size && Allocate(other._size))
		{
			memcpy(_data, other._data, other._size);
			_data[other._size] = '\0';
			_caret = other._caret;
		}
		else
		{
			Deallocate();
		}
	}

	void StringStream::MoveFromOther(StringStream&& other) noexcept(true)
	{
		Deallocate();

		_data	= other._data;
		_size	= other._size;
		_caret	= other._caret;

		other._data		= nullptr;
		other._size		= 0;
		other._caret	= 0;
	}

	void StringStream::Set(const char* str, std::size_t size) noexcept(true)
	{
		ScopeCriticalSection guard{ _section };
		if (str && size && Allocate(size))
		{
			memcpy(_data, str, size);
			_data[size] = '\0';
			_caret = 0;
		}
		else
		{
			Deallocate();
		}
	}

	void StringStream::SetSize(std::size_t newsize)
	{
		ScopeCriticalSection guard{ _section };

		if (!Allocate(newsize))
			RuntimeError("MemoryStream: Out of memory");
	}

	void StringStream::Clear() noexcept(true)
	{
		Deallocate();
	}

	std::string StringStream::GetStdString() const noexcept(true)
	{
		ScopeCriticalSection guard{ _section };
		return (_data && _size) ? std::string(_data, static_cast<std::size_t>(_size)) : std::string();
	}
}