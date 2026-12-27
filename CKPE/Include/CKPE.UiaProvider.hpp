#pragma once

#include <windows.h>
#include <commctrl.h>
#include <uiautomationcore.h>
#include <uiautomationcoreapi.h>

// Идентификаторы UIA (определены вручную, чтобы не тянуть полный uiautomation.h)
#define UIA_ClassNamePropertyId        (30012)
#define UIA_ControlTypePropertyId      (30003)
#define UIA_DataItemControlTypeId      (50029)
#define UIA_HasKeyboardFocusPropertyId (30008)
#define UIA_IsContentElementPropertyId (30017)
#define UIA_IsControlElementPropertyId (30016)
#define UIA_IsEnabledPropertyId        (30010)
#define UIA_IsKeyboardFocusablePropertyId (30009)
#define UIA_IsOffscreenPropertyId      (30022)
#define UIA_ItemContainerPatternId     (10019)
#define UIA_ListControlTypeId          (50008)
#define UIA_NamePropertyId             (30005)
#define UIA_ProviderDescriptionPropertyId (30107)
#define UIA_ScrollItemPatternId        (10017)
#define UIA_SelectionItemPatternId     (10010)
#define UIA_SelectionPatternId         (10001)
#define UIA_TextControlTypeId          (50020)
#define UIA_VirtualizedItemPatternId   (10020)

#include <oleauto.h>
#include <atomic>
#include <memory>
#include <new>
#include <algorithm>
#include <string>
#include <vector>

namespace CKPE {

// ---------------------------------------------------------------------------
// Состояние одного сабклассированного ListView (разделяется всеми провайдерами)
// ---------------------------------------------------------------------------
struct State
{
    HWND  hwnd;
    DWORD owner;
    LONG  id;
    LONG  generation = 1;
    bool  alive         = true;
    bool  changePending = false;

    bool valid() const noexcept
    {
        return GetCurrentThreadId() == owner && alive && IsWindow(hwnd);
    }

    // Список в report-виде (только в нём есть колонки и подтаблицы)
    bool reportView() const noexcept
    {
        return (GetWindowLongPtrW(hwnd, GWL_STYLE) & LVS_TYPEMASK) == LVS_REPORT;
    }

    int count() const
    {
        return ListView_GetItemCount(hwnd);
    }

    int cols() const
    {
        HWND h = ListView_GetHeader(hwnd);
        return h ? Header_GetItemCount(h) : 1;
    }

    bool range(int& first, int& last) const
    {
        first = ListView_GetTopIndex(hwnd);
        last  = std::min(count() - 1, first + ListView_GetCountPerPage(hwnd));

        RECT c{}, r{};
        GetClientRect(hwnd, &c);

        while (last >= first &&
              (!ListView_GetItemRect(hwnd, last, &r, LVIR_BOUNDS) || r.top >= c.bottom))
        {
            --last;
        }

        return first <= last && first >= 0;
    }

    std::wstring name(int row, int col) const
    {
        std::vector<wchar_t> b(256);

        for (;;)
        {
            LVITEMW i{};
            i.iSubItem   = col;
            i.pszText    = b.data();
            i.cchTextMax = (int)b.size();

            auto n = SendMessageW(hwnd, LVM_GETITEMTEXTW, row, reinterpret_cast<LPARAM>(&i));

            if (n < (LRESULT)b.size() - 1 || b.size() >= 65536)
            {
                return std::wstring(b.data(), (size_t)std::max<LRESULT>(0, n));
            }

            b.resize(b.size() * 2);
        }
    }
};

inline std::atomic<LONG> nextId{1};

// ---------------------------------------------------------------------------
// Провайдер элемента: root (row<0), item строки (col<0) или ячейки
// ---------------------------------------------------------------------------
class Provider final : public IRawElementProviderSimple,
                       public IRawElementProviderFragment,
                       public IRawElementProviderFragmentRoot,
                       public IItemContainerProvider,
                       public IVirtualizedItemProvider,
                       public ISelectionProvider,
                       public ISelectionItemProvider,
                       public IScrollItemProvider
{
    std::atomic<ULONG> refs{1};
    std::shared_ptr<State> s;
    const int row, col;
    const LONG gen;

    bool root() const { return row < 0; }
    bool item() const { return row >= 0 && col < 0; }

    bool valid() const
    {
        return s->valid() &&
              (root() || (gen == s->generation && row < s->count() && col < s->cols()));
    }

    Provider* make(int r, int c = -1) const noexcept
    {
        return new (std::nothrow) Provider(s, r, c);
    }

    HRESULT frag(int r, int c, IRawElementProviderFragment** out)
    {
        auto p = make(r, c);
        if (!p) return E_OUTOFMEMORY;
        *out = p;
        return S_OK;
    }

    HRESULT simple(int r, int c, IRawElementProviderSimple** out)
    {
        auto p = make(r, c);
        if (!p) return E_OUTOFMEMORY;
        *out = p;
        return S_OK;
    }

    HRESULT str(VARIANT* v, const wchar_t* val)
    {
        // FIX: vt выставляем только после успешной аллокации,
        // иначе при нехватке памяти в VARIANT останется VT_BSTR с нулевым указателем
        auto b = SysAllocString(val);
        if (!b) return E_OUTOFMEMORY;
        v->vt      = VT_BSTR;
        v->bstrVal = b;
        return S_OK;
    }

    void flag(VARIANT* v, bool val)
    {
        v->vt      = VT_BOOL;
        v->boolVal = val ? VARIANT_TRUE : VARIANT_FALSE;
    }

    bool rect(RECT& r) const
    {
        if (root())
        {
            return GetWindowRect(s->hwnd, &r);
        }

        bool ok = (col < 0)
            ? ListView_GetItemRect(s->hwnd, row, &r, LVIR_BOUNDS)
            : ListView_GetSubItemRect(s->hwnd, row, col, LVIR_BOUNDS, &r);

        if (!ok) return false;

        MapWindowPoints(s->hwnd, nullptr, reinterpret_cast<POINT*>(&r), 2);
        return true;
    }

    bool offscreen() const
    {
        if (!IsWindowVisible(s->hwnd)) return true;

        if (root()) return false;

        RECT r{}, client{}, intersection{};
        if (!rect(r) || !GetClientRect(s->hwnd, &client)) return true;

        MapWindowPoints(s->hwnd, nullptr, reinterpret_cast<POINT*>(&client), 2);
        return !IntersectRect(&intersection, &r, &client);
    }

    HRESULT changeSelection(bool clear, bool select)
    {
        if (!valid() || !item()) return UIA_E_ELEMENTNOTAVAILABLE;

        if (clear)
        {
            ListView_SetItemState(s->hwnd, -1, 0, LVIS_SELECTED);
        }

        if (select && !clear &&
            (GetWindowLongPtrW(s->hwnd, GWL_STYLE) & LVS_SINGLESEL) &&
            ListView_GetSelectedCount(s->hwnd) > 0 &&
            !(ListView_GetItemState(s->hwnd, row, LVIS_SELECTED) & LVIS_SELECTED))
        {
            return UIA_E_INVALIDOPERATION;
        }

        ListView_SetItemState(s->hwnd, row, select ? LVIS_SELECTED : 0, LVIS_SELECTED);
        return S_OK;
    }

    static constexpr wchar_t kPropName[] = L"CKPE_UIA_Experimental_937";
    static constexpr UINT_PTR kSubclassId = 937;
public:
    Provider(std::shared_ptr<State> state, int r = -1, int c = -1)
        : s(std::move(state)), row(r), col(c), gen(s->generation)
    {
    }

    // --- IUnknown ----------------------------------------------------------

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID i, void** out) override
    {
        if (!out) return E_POINTER;
        *out = nullptr;

        if (i == IID_IUnknown || i == __uuidof(IRawElementProviderSimple))
            *out = static_cast<IRawElementProviderSimple*>(this);
        else if (i == __uuidof(IRawElementProviderFragment))
            *out = static_cast<IRawElementProviderFragment*>(this);
        else if (root() && i == __uuidof(IRawElementProviderFragmentRoot))
            *out = static_cast<IRawElementProviderFragmentRoot*>(this);
        else if (root() && i == __uuidof(IItemContainerProvider))
            *out = static_cast<IItemContainerProvider*>(this);
        else if (root() && i == __uuidof(ISelectionProvider))
            *out = static_cast<ISelectionProvider*>(this);
        else if (item() && i == __uuidof(IVirtualizedItemProvider))
            *out = static_cast<IVirtualizedItemProvider*>(this);
        else if (item() && i == __uuidof(ISelectionItemProvider))
            *out = static_cast<ISelectionItemProvider*>(this);
        else if (item() && i == __uuidof(IScrollItemProvider))
            *out = static_cast<IScrollItemProvider*>(this);
        else
            return E_NOINTERFACE;

        AddRef();
        return S_OK;
    }

    ULONG STDMETHODCALLTYPE AddRef()  override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override
    {
        auto n = --refs;
        if (!n) delete this;
        return n;
    }

    // --- IRawElementProviderSimple -----------------------------------------

    HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions* out) override
    {
        if (!out) return E_POINTER;
        *out = (ProviderOptions)(ProviderOptions_ServerSideProvider |
                                 ProviderOptions_UseComThreading);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID id, IUnknown** out) override
    {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (!valid()) return UIA_E_ELEMENTNOTAVAILABLE;

        if (root() && id == UIA_ItemContainerPatternId)
            *out = static_cast<IItemContainerProvider*>(this);
        else if (root() && id == UIA_SelectionPatternId)
            *out = static_cast<ISelectionProvider*>(this);
        else if (item() && id == UIA_VirtualizedItemPatternId)
            *out = static_cast<IVirtualizedItemProvider*>(this);
        else if (item() && id == UIA_SelectionItemPatternId)
            *out = static_cast<ISelectionItemProvider*>(this);
        else if (item() && id == UIA_ScrollItemPatternId)
            *out = static_cast<IScrollItemProvider*>(this);

        if (*out) AddRef();
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID id, VARIANT* v) override
    {
        if (!v) return E_POINTER;
        VariantInit(v);
        if (!valid()) return UIA_E_ELEMENTNOTAVAILABLE;

        try
        {
            switch (id)
            {
                case UIA_ControlTypePropertyId:
                    v->vt   = VT_I4;
                    v->lVal = root() ? UIA_ListControlTypeId
                            : item() ? UIA_DataItemControlTypeId
                                     : UIA_TextControlTypeId;
                    break;

                case UIA_NamePropertyId:
                    if (!root())
                    {
                        return str(v, s->name(row, std::max(0, col)).c_str());
                    }
                    break;

                case UIA_IsControlElementPropertyId:
                case UIA_IsContentElementPropertyId:
                    flag(v, true);
                    break;

                case UIA_IsOffscreenPropertyId:
                    flag(v, offscreen());
                    break;

                case UIA_IsEnabledPropertyId:
                    flag(v, IsWindowEnabled(s->hwnd));
                    break;

                case UIA_IsKeyboardFocusablePropertyId:
                    flag(v, root() || item());
                    break;

                case UIA_HasKeyboardFocusPropertyId:
                    flag(v, GetFocusWindow());
                    break;

                case UIA_ClassNamePropertyId:
                    return str(v, root() ? L"SysListView32"
                            : item() ? L"ListItem"
                                     : L"ListSubItem");

                case UIA_ProviderDescriptionPropertyId:
                    return str(v, L"Experimental native list viewport provider");
            }

            return S_OK;
        }
        catch (...)
        {
            VariantClear(v);
            return E_OUTOFMEMORY;
        }
    }

    bool GetFocusWindow() const
    {
        return ::GetFocus() == s->hwnd &&
              (root() || (item() &&
              (ListView_GetItemState(s->hwnd, row, LVIS_FOCUSED) & LVIS_FOCUSED)));
    }

    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(IRawElementProviderSimple** out) override
    {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (!valid()) return UIA_E_ELEMENTNOTAVAILABLE;

        return root() ? UiaHostProviderFromHwnd(s->hwnd, out) : S_OK;
    }

    // --- IRawElementProviderFragment ----------------------------------------

    HRESULT STDMETHODCALLTYPE Navigate(NavigateDirection dir,
                                       IRawElementProviderFragment** out) override
    {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (!valid()) return UIA_E_ELEMENTNOTAVAILABLE;

        int first = 0, last = -1;
        bool has = s->range(first, last);
        int nc = s->cols();

        // FIX: подтаблицы существуют только в report-виде,
        // в остальных видах у item не должно быть дочерних элементов
        bool hasSubItems = item() && s->reportView() && nc > 0;

        if (root())
        {
            if (has && dir == NavigateDirection_FirstChild) return frag(first, -1, out);
            if (has && dir == NavigateDirection_LastChild)  return frag(last, -1, out);
        }
        else if (item())
        {
            if (dir == NavigateDirection_Parent) return frag(-1, -1, out);

            if (dir == NavigateDirection_FirstChild && hasSubItems) return frag(row, 0, out);
            if (dir == NavigateDirection_LastChild  && hasSubItems) return frag(row, nc - 1, out);

            if (has && dir == NavigateDirection_NextSibling     && row >= first && row <  last)
                return frag(row + 1, -1, out);
            if (has && dir == NavigateDirection_PreviousSibling && row >  first && row <= last)
                return frag(row - 1, -1, out);
        }
        else
        {
            if (dir == NavigateDirection_Parent) return frag(row, -1, out);

            if (dir == NavigateDirection_NextSibling     && col + 1 < nc) return frag(row, col + 1, out);
            if (dir == NavigateDirection_PreviousSibling && col > 0)      return frag(row, col - 1, out);
        }

        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY** out) override
    {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (!valid()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (root()) return S_OK;

        LONG id[5] = { UiaAppendRuntimeId, s->id, gen, row, col };
        auto a = SafeArrayCreateVector(VT_I4, 0, 5);
        if (!a) return E_OUTOFMEMORY;

        for (LONG i = 0; i < 5; i++)
        {
            if (FAILED(SafeArrayPutElement(a, &i, &id[i])))
            {
                SafeArrayDestroy(a);
                return E_FAIL;
            }
        }

        *out = a;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect* out) override
    {
        if (!out) return E_POINTER;
        *out = {};
        if (!valid()) return UIA_E_ELEMENTNOTAVAILABLE;

        RECT r{};
        if (rect(r))
        {
            *out = { (double)r.left, (double)r.top,
                     (double)(r.right - r.left), (double)(r.bottom - r.top) };
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetEmbeddedFragmentRoots(SAFEARRAY** out) override
    {
        if (!out) return E_POINTER;
        *out = nullptr;
        return valid() ? S_OK : UIA_E_ELEMENTNOTAVAILABLE;
    }

    HRESULT STDMETHODCALLTYPE SetFocus() override
    {
        if (!valid()) return UIA_E_ELEMENTNOTAVAILABLE;

        if (item())
        {
            ListView_SetItemState(s->hwnd, row, LVIS_FOCUSED, LVIS_FOCUSED);
        }
        ::SetFocus(s->hwnd);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_FragmentRoot(IRawElementProviderFragmentRoot** out) override
    {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (!valid()) return UIA_E_ELEMENTNOTAVAILABLE;

        auto p = make(-1);
        if (!p) return E_OUTOFMEMORY;
        *out = p;
        return S_OK;
    }

    // --- IRawElementProviderFragmentRoot -------------------------------------

    HRESULT STDMETHODCALLTYPE ElementProviderFromPoint(double x, double y,
                                                       IRawElementProviderFragment** out) override
    {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (!valid()) return UIA_E_ELEMENTNOTAVAILABLE;

        LVHITTESTINFO hit{};
        hit.pt = { (LONG)x, (LONG)y };
        ScreenToClient(s->hwnd, &hit.pt);

        int r = ListView_SubItemHitTest(s->hwnd, &hit);

        // FIX: вне report-вида подтаблиц нет — возвращаем элемент строки
        if (r >= 0)
            return frag(r, s->reportView() ? hit.iSubItem : -1, out);

        return frag(-1, -1, out);
    }

    HRESULT STDMETHODCALLTYPE GetFocus(IRawElementProviderFragment** out) override
    {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (!valid()) return UIA_E_ELEMENTNOTAVAILABLE;

        if (::GetFocus() != s->hwnd) return S_OK;

        int r = ListView_GetNextItem(s->hwnd, -1, LVNI_FOCUSED);

        // FIX: нет сфокусированной строки — фокуса нет (nullptr),
        // а не root-элемент
        if (r < 0) return S_OK;

        return frag(r, -1, out);
    }

    // --- IItemContainerProvider ----------------------------------------------

    HRESULT STDMETHODCALLTYPE FindItemByProperty(IRawElementProviderSimple* start,
                                                 PROPERTYID prop, VARIANT value,
                                                 IRawElementProviderSimple** out) override
    {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (!valid() || !root()) return UIA_E_ELEMENTNOTAVAILABLE;

        int from = -1;

        if (start)
        {
            IRawElementProviderFragment* f = nullptr;
            auto hr = start->QueryInterface(__uuidof(IRawElementProviderFragment), (void**)&f);
            if (FAILED(hr) || !f) return E_INVALIDARG;

            SAFEARRAY* a = nullptr;
            hr = f->GetRuntimeId(&a);
            f->Release();

            if (FAILED(hr) || !a)
            {
                if (a) SafeArrayDestroy(a);
                return E_INVALIDARG;
            }

            VARTYPE vt = VT_EMPTY;
            LONG lo = 0, hi = 0, ids[5]{};

            bool ok = SafeArrayGetDim(a) == 1 &&
                      SUCCEEDED(SafeArrayGetVartype(a, &vt)) && vt == VT_I4 &&
                      SafeArrayGetElemsize(a) == sizeof(LONG) &&
                      SUCCEEDED(SafeArrayGetLBound(a, 1, &lo)) &&
                      SUCCEEDED(SafeArrayGetUBound(a, 1, &hi)) &&
                      lo == 0 && hi == 4;

            for (LONG j = 0; j < 5 && ok; j++)
            {
                ok = SUCCEEDED(SafeArrayGetElement(a, &j, &ids[j]));
            }

            auto destroy = SafeArrayDestroy(a);

            if (!ok || FAILED(destroy) ||
                ids[0] != UiaAppendRuntimeId || ids[1] != s->id ||
                ids[2] != s->generation      || ids[4] != -1   ||
                ids[3] < 0 || ids[3] >= s->count())
            {
                return E_INVALIDARG;
            }

            from = ids[3];
        }

        int result = -1;

        if (prop == 0)
        {
            if (from + 1 < s->count()) result = from + 1;
        }
        // FIX: VT_EMPTY при поиске по свойству означает «следующий элемент,
        // поддерживающий это свойство», а не E_INVALIDARG
        else if (prop == UIA_NamePropertyId && value.vt == VT_EMPTY)
        {
            if (from + 1 < s->count()) result = from + 1;
        }
        else if (prop == UIA_NamePropertyId && value.vt == VT_BSTR && value.bstrVal)
        {
            try
            {
                for (int i = from + 1; i < s->count(); i++)
                {
                    if (s->name(i, 0) == value.bstrVal)
                    {
                        result = i;
                        break;
                    }
                }
            }
            catch (...)
            {
                return E_OUTOFMEMORY;
            }
        }
        else
        {
            return E_INVALIDARG;
        }

        return (result < 0) ? S_OK : simple(result, -1, out);
    }

    // --- IVirtualizedItemProvider / IScrollItemProvider -----------------------

    HRESULT STDMETHODCALLTYPE Realize() override
    {
        return (valid() && item() && ListView_EnsureVisible(s->hwnd, row, FALSE))
            ? S_OK : UIA_E_ELEMENTNOTAVAILABLE;
    }

    HRESULT STDMETHODCALLTYPE ScrollIntoView() override
    {
        return Realize();
    }

    // --- ISelectionProvider ----------------------------------------------------

    HRESULT STDMETHODCALLTYPE GetSelection(SAFEARRAY** out) override
    {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (!valid()) return UIA_E_ELEMENTNOTAVAILABLE;

        std::vector<int> selected;
        try
        {
            int approx = ListView_GetSelectedCount(s->hwnd);
            if (approx > 0) selected.reserve(approx);

            for (int r = ListView_GetNextItem(s->hwnd, -1, LVNI_SELECTED); r >= 0;
                r = ListView_GetNextItem(s->hwnd, r, LVNI_SELECTED))
            {
                selected.push_back(r);
            }
        }
        catch (...)
        {
            return E_OUTOFMEMORY;
        }

        auto a = SafeArrayCreateVector(VT_UNKNOWN, 0, (ULONG)selected.size());
        if (!a) return E_OUTOFMEMORY;

        LONG pos = 0;
        for (int r : selected)
        {
            auto p = make(r);
            if (!p)
            {
                SafeArrayDestroy(a);
                return E_OUTOFMEMORY;
            }

            auto hr = SafeArrayPutElement(a, &pos, static_cast<IRawElementProviderSimple*>(p));
            p->Release();

            if (FAILED(hr))
            {
                SafeArrayDestroy(a);
                return hr;
            }
            ++pos;
        }

        *out = a;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_CanSelectMultiple(BOOL* out) override
    {
        if (!out) return E_POINTER;
        *out = FALSE;
        if (!valid()) return UIA_E_ELEMENTNOTAVAILABLE;

        *out = !(GetWindowLongPtrW(s->hwnd, GWL_STYLE) & LVS_SINGLESEL);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_IsSelectionRequired(BOOL* out) override
    {
        if (!out) return E_POINTER;
        *out = FALSE;
        return valid() ? S_OK : UIA_E_ELEMENTNOTAVAILABLE;
    }

    // --- ISelectionItemProvider -------------------------------------------------

    HRESULT STDMETHODCALLTYPE Select()               override { return changeSelection(true,  true);  }
    HRESULT STDMETHODCALLTYPE AddToSelection()        override { return changeSelection(false, true);  }
    HRESULT STDMETHODCALLTYPE RemoveFromSelection()   override { return changeSelection(false, false); }

    HRESULT STDMETHODCALLTYPE get_IsSelected(BOOL* out) override
    {
        if (!out) return E_POINTER;
        *out = FALSE;
        if (!valid()) return UIA_E_ELEMENTNOTAVAILABLE;

        *out = (ListView_GetItemState(s->hwnd, row, LVIS_SELECTED) & LVIS_SELECTED) != 0;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_SelectionContainer(IRawElementProviderSimple** out) override
    {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (!valid()) return UIA_E_ELEMENTNOTAVAILABLE;

        return simple(-1, -1, out);
    }

    // --- События структуры и сабклассинг ----------------------------------------

    static UINT UpdateMessage()
    {
        static UINT m = RegisterWindowMessageW(L"CKPE_UIA_Experimental_Structure_20261224");
        return m;
    }

    static LRESULT CALLBACK Subclass(HWND h, UINT m, WPARAM w, LPARAM l,
                                     UINT_PTR id, DWORD_PTR data)
    {
        auto* p = reinterpret_cast<Provider*>(data);

        // FIX: RegisterWindowMessageW никогда не возвращает 0,
        // лишняя проверка убрана
        if (m == UpdateMessage())
        {
            p->s->changePending = false;
            if (UiaClientsAreListening())
            {
                UiaRaiseStructureChangedEvent(p, StructureChangeType_ChildrenInvalidated,
                                              nullptr, 0);
            }
            return 0;
        }

        bool changed = false;

        // FIX: безусловный вызов на каждый WM_GETOBJECT — UiaReturnRawElementProvider
        // сама разбирает lParam (UiaRootObjectId, MSAA-мост, OBJID_CLIENT).
        // Фильтр по UiaRootObjectId ломал клиентов, приходящих через MSAA
        if (m == WM_GETOBJECT)
        {
            return UiaReturnRawElementProvider(h, w, l, p);
        }

        if (m == WM_NCDESTROY)
        {
            p->s->alive = false;
            RemovePropW(h, kPropName);
            RemoveWindowSubclass(h, Subclass, id);
            UiaReturnRawElementProvider(h, 0, 0, nullptr);
            p->Release();
            return DefSubclassProc(h, m, w, l);
        }

        switch (m)
        {
        // Структурные изменения: инвалидируем поколение (идентичность строк)
        case LVM_INSERTITEMA:
        case LVM_INSERTITEMW:
        case LVM_DELETEITEM:
        case LVM_DELETEALLITEMS:
        case LVM_SETITEMCOUNT:
        case LVM_SORTITEMS:
        case LVM_SORTITEMSEX:
        case LVM_INSERTCOLUMNA:
        case LVM_INSERTCOLUMNW:
        case LVM_DELETECOLUMN:
            ++p->s->generation;
            changed = true;
            break;

            // LVM_SETITEM часто используют для смены состояния/иконки —
            // сбрасываем поколение только если меняются данные или текст элемента
        case LVM_SETITEMA:
        case LVM_SETITEMW:
        {
            const auto* item = reinterpret_cast<const LVITEMW*>(l);
            if (item && (item->mask & (LVIF_TEXT | LVIF_PARAM)))
            {
                ++p->s->generation;
            }
            changed = true;
            break;
        }

        // Изменение текста ячейки, скролл, клавиатура и ресайз не меняют
        // состав и порядок строк — поколение не трогаем
        case LVM_SETITEMTEXTA:
        case LVM_SETITEMTEXTW:
        case WM_VSCROLL:
        case WM_HSCROLL:
        case WM_MOUSEWHEEL:
        case WM_KEYDOWN:
        case LVM_ENSUREVISIBLE:
        case LVM_SCROLL:
        case WM_SIZE:
            changed = true;
            break;
        }

        p->AddRef();
        auto result = DefSubclassProc(h, m, w, l);

        if (changed && p->s->alive && !p->s->changePending && UiaClientsAreListening())
        {
            p->s->changePending = PostMessageW(h, UpdateMessage(), 0, 0) != FALSE;
        }

        p->Release();
        return result;
    }

    // Результат подключения:
    //   Failed           — окно не подошло или сабклассинг не удался
    //   AlreadyAttached  — к этому окну провайдер уже подключён
    //   Attached         — подключено только что
    enum class AttachResult
    {
        Failed,
        AlreadyAttached,
        Attached
    };

    static AttachResult Attach(HWND h)
    {
        if (!IsWindow(h) ||
            GetWindowThreadProcessId(h, nullptr) != GetCurrentThreadId())
        {
            return AttachResult::Failed;
        }

        if (GetPropW(h, kPropName))
        {
            return AttachResult::AlreadyAttached;
        }

        try
        {
            auto state = std::make_shared<State>();
            state->hwnd  = h;
            state->owner = GetCurrentThreadId();
            state->id    = nextId++;

            auto p = new (std::nothrow) Provider(state);
            if (!p) return AttachResult::Failed;

            if (!SetWindowSubclass(h, Subclass, kSubclassId, reinterpret_cast<DWORD_PTR>(p)))
            {
                p->Release();
                return AttachResult::Failed;
            }

            if (!SetPropW(h, kPropName, p))
            {
                RemoveWindowSubclass(h, Subclass, kSubclassId);
                p->Release();
                return AttachResult::Failed;
            }

            return AttachResult::Attached;
        }
        catch (...)
        {
            return AttachResult::Failed;
        }
    }

    static bool Detach(HWND h)
    {
        if (!IsWindow(h) ||
            GetWindowThreadProcessId(h, nullptr) != GetCurrentThreadId())
        {
            return false;
        }

        auto* p = reinterpret_cast<Provider*>(GetPropW(h, kPropName));
        if (!p) return false;

        p->s->alive = false;
        RemovePropW(h, kPropName);
        RemoveWindowSubclass(h, Subclass, kSubclassId);

        // Отвязываем провайдер от HWND в подсистеме UIA,
        // чтобы клиенты больше не получали старый указатель
        UiaReturnRawElementProvider(h, 0, 0, nullptr);

        p->Release();
        return true;
    }
};

}
