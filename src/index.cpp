#include "search.h"
#import "C:\Program Files\Common Files\System\ado\msado15.dll" rename("EOF", "EndOfFile") rename("BOF", "BeginOfFile") rename("GetObject", "GetObjectADO") rename("GetClassName", "GetClassNameADO") rename("ReportEvent", "ReportEventADO") rename("CopyFile", "CopyFileADO") rename("MoveFile", "MoveFileADO") rename("DeleteFile", "DeleteFileADO") rename("Properties", "AdoProperties")
vector<Item> indexed(const wstring& q, unsigned gen, const std::atomic_uint& current, bool& error,
                     bool content, Scope scope)
{
    vector<Item> files;
    if (q.size() < 2 || q.size() > 80)
        return files;
    for (auto ch : q)
        if (!iswalnum(ch) && ch != L' ' && ch != L'.' && ch != L'-' && ch < 128)
            return files;
    try
    {
        ADODB::_ConnectionPtr db;
        if (FAILED(db.CreateInstance(__uuidof(ADODB::Connection))))
        {
            error = true;
            return files;
        }
        db->ConnectionTimeout = 2;
        db->CommandTimeout = 3;
        db->Open(L"Provider=Search.CollatorDSO;Extended Properties='Application=Windows';", L"", L"",
                 ADODB::adConnectUnspecified);
        if (gen != current)
            return files;
        wstring where = L"System.FileName LIKE '%" + q + L"%'";
        if (content && q.size() >= 3 &&
            q.find_first_not_of(L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 ") ==
                wstring::npos)
            where = L"(" + where + L" OR CONTAINS(System.Search.Contents, '\"" + q + L"\"'))";
        if (scope == Scope::Folders)
            where += L" AND System.Kind = 'folder'";
        else if (scope == Scope::Images)
            where += L" AND System.Kind = 'picture'";
        else if (scope == Scope::Documents)
            where += L" AND System.Kind = 'document'";
        auto sql = L"SELECT TOP 32 System.ItemPathDisplay FROM SYSTEMINDEX WHERE scope='file:' AND " + where;
        auto rows = db->Execute(sql.c_str(), nullptr, ADODB::adCmdText);
        while (rows && !rows->EndOfFile && gen == current)
        {
            auto value = rows->Fields->GetItem(long(0))->Value;
            if (value.vt == VT_BSTR)
            {
                wstring path = value.bstrVal;
                if (local(path))
                {
                    auto attr = GetFileAttributesW(path.c_str());
                    if (attr != INVALID_FILE_ATTRIBUTES &&
                        !(attr &
                          (FILE_ATTRIBUTE_OFFLINE | FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_SYSTEM)))
                    {
                        bool folder = attr & FILE_ATTRIBUTE_DIRECTORY;
                        auto name = fs::path(path).filename().wstring();
                        files.emplace_back(
                            name, path, folder ? L"Folder" : L"File", folder ? Kind::Folder : Kind::File,
                            content && lower(name).find(lower(q)) == wstring::npos ? L"content" : L"");
                    }
                }
            }
            rows->MoveNext();
        }
    }
    catch (...)
    {
        error = true;
    }
    return files;
}
