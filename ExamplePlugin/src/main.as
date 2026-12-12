json@[] nullJsonArray() {
    return { };
}

json@ nullJsonObject() {
    return json();
}

class TestChild {
    TestChild() {
    }
    TestChild(const json&in j) {
        m_child = bool(j is null ? false : j["child"] is null ? false : j["child"]);
    }
    json opImplConv() {
        json@ j = json();
        j["child"] = m_child;
        return j;
    }

    void setChild(bool child) {
        m_child = child;
    }
    bool m_child = false;
};

class TestJSON {
    TestJSON() {
    }
    TestJSON(const json&in j) {
        m_child = j["child"] ;
        m_test = double(j["test"]);
        m_isOpen = bool(j["isOpen"]);
        json testArray = j["testArray"];
        for (uint i = 0; i < testArray.getSize(); ++i) {
            m_testArray.insertAt(i, testArray[i]);
        }
    }

    json opImplConv() {
        json@ j = json();

        j["child"] = m_child;
        j["test2"] = nullJsonObject();
        j["test"] = m_test;
        j["isOpen"] = m_isOpen;
        j["testArray"] = nullJsonArray();
        foreach (TestChild ch : m_testArray) {
            j["testArray"].push_back(ch);
        }

        return j;
    }

    private TestChild m_child;
    private double m_test = 1.0;
    private bool m_isOpen = false;
    array<TestChild> m_testArray;
}

// The plugin: the editor creates it once it's loaded, and calls what it overrides
class ExamplePlugin : EditorPlugin {
    void onLoad() override {
        ImVec2 t = ImGui::CalcTextSize("Test");
        log::info(format("X {}, Y {}", t.x, t.y));
        ImVec2 u = ImGui::GetDPIScaledSize(1.f, 1.f);
        log::info(format("X {}, Y {}", u.x, u.y));

        ImVec2 v = ImGui::GetDPIScaledSize(ImVec2(2.f, 2.f));
        log::info(format("X {}, Y {}", v.x, v.y));

        // A button that can go on any toolbar: it starts on the Plugins toolbar, and Customize Toolbars puts it elsewhere
        editor.addToolbarAction("greet", "", "Say Hello", "Logs a greeting to the Plugin Log", ToolbarCallback(this.greet), ToolbarCondition(this.greeted));

        log::info("Loaded");
        json@ j = jsonParseFile("test.json");

        TestJSON test = j is null ? TestJSON() : j;
        json@ js = test;
        log::info("\n" + js.dump(4));
        jsonWriteFile(js, "test.json");
    }

    void onDraw() override {
        if (!m_didDraw) {
            log::info("Draw");
            m_didDraw = true;
        }
    }

    void onUnload() override {
        log::info("Unloaded");
    }

    void greet() {
        m_greetings++;
        log::info(format("Hello! ({} so far)", m_greetings));
    }

    // Shown checked once it's greeted
    bool greeted() {
        return m_greetings > 0;
    }

    private bool m_didDraw = false;
    private int m_greetings = 0;
}
