#include <wx/wx.h>

class App final : public wxApp
{
public:
    bool OnInit() override
    {
        auto* frame = new wxFrame(nullptr, wxID_ANY, "OHS AudioManager v0.1.0");
        frame->Show(true);
        return true;
    }
};

wxIMPLEMENT_APP(App);
