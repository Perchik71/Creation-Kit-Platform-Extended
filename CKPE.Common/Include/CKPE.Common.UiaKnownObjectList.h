#pragma once

#include <objbase.h>
#include <cwchar>
#include <string>

#include <CKPE.UiaProvider.hpp>
#include <CKPE.Logger.h>

namespace CKPE
{
    namespace Common
    {
        // Подключает провайдера к «известному» списку объектов Creation Kit:
        // dialog 1041, класс SysListView32, report-вид без virtual data, наш тред и процесс
        inline void AttachKnownObjectWindow(HWND parent, HWND list) noexcept
        {
            auto fail = [](const char* reason) noexcept
                {
                    _WARNING_EX("UIA: attach skipped - {}", reason);
                    return;
                };

            // окно должно существовать, быть прямым потомком parent с ID 1041
            if (!IsWindow(parent) || !IsWindow(list))
                return fail("window handle is not valid");
            if (GetParent(list) != parent)
                return fail("list is not a direct child of the parent window");
            if (GetDlgCtrlID(list) != 1041)
                return fail("list control id is not 1041");

            // и parent, и list должны жить в нашем треде и процессе
            DWORD ownerPid = 0, parentPid = 0;
            const auto tid = GetCurrentThreadId();
            const auto pid = GetCurrentProcessId();

            if ((GetWindowThreadProcessId(parent, std::addressof(parentPid)) != tid) || (parentPid != pid))
                return fail("parent window belongs to another thread/process");
            if ((GetWindowThreadProcessId(list, std::addressof(ownerPid)) != tid) || (ownerPid != pid))
                return fail("list window belongs to another thread/process");

            // список — обычный SysListView32 в report-виде без LVS_OWNERDATA
            char cls[64]{};
            if (!GetClassNameA(list, cls, 64))
                return fail("GetClassNameA failed");
            if (_stricmp(cls, WC_LISTVIEW))
                return fail(std::format("unexpected list class '{}'", cls).c_str());

            const auto style = GetWindowLongPtrW(list, GWL_STYLE);
            if ((style & LVS_TYPEMASK) != LVS_REPORT)
                return fail("list is not in report view");
            if (style & LVS_OWNERDATA)
                return fail("list uses LVS_OWNERDATA (virtual data), unsupported");

            // сабклассинг и WM_GETOBJECT живут только в STA
            APTTYPE apt{};
            APTTYPEQUALIFIER qualifier{};
            if (FAILED(CoGetApartmentType(std::addressof(apt), std::addressof(qualifier))))
                return fail("CoGetApartmentType failed");
            if ((apt != APTTYPE_STA) && (apt != APTTYPE_MAINSTA))
                return fail("thread is not STA");

            const auto result = CKPE::Provider::Attach(list);
            switch (result)
            {
            case CKPE::Provider::AttachResult::Attached:
            {
                // рапортуем только первое подключение к данному окну
                _MESSAGE_EX("UIA: provider attached to object list (hwnd {:p})", (void*)list);
                return;
            }

            case CKPE::Provider::AttachResult::AlreadyAttached:
                // повторное подключение — норма, не шумим
                return;

            case CKPE::Provider::AttachResult::Failed:
            default:
                return fail("Provider::Attach failed");
            }

            return;
        }
    }
}
