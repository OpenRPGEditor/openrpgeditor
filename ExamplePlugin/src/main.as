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
// A drawing tool: drag out a rectangle, and the selection is drawn on every other tile of it, like a checkerboard
class CheckerboardTool : MapTool {
    string name() const override { return "Checkerboard"; }
    string description() const override { return "Drag to draw the selection on every other tile of a rectangle."; }
    string undoText() const override { return "Draw Checkerboard"; }

    void begin(MapStroke@ stroke) override { move(stroke); }
    // Nothing is drawn until the mouse comes up, until then it's shown with the tiles it'll get
    void move(MapStroke@ stroke) override { stroke.setPaintPreview(cells(stroke), stroke.startX, stroke.startY); }
    void end(MapStroke@ stroke) override {
        stroke.paint(cells(stroke), stroke.startX, stroke.startY);
        stroke.clearPreview();
    }

    private array<MapCell>@ cells(MapStroke@ stroke) const {
        array<MapCell>@ checkered = array<MapCell>();
        foreach (MapCell cell : stroke.rectangleCells(stroke.startX, stroke.startY, stroke.x, stroke.y)) {
            if ((cell.x + cell.y - stroke.startX - stroke.startY) % 2 == 0) {
                checkered.insertLast(cell);
            }
        }
        return checkered;
    }
}

class ExamplePlugin : EditorPlugin {
    void onLoad() override {
        ImVec2 t = ImGui::CalcTextSize("Test");
        log::info(format("X {}, Y {}", t.x, t.y));
        ImVec2 u = ImGui::GetScaledSize(1.f, 1.f);
        log::info(format("X {}, Y {}", u.x, u.y));

        ImVec2 v = ImGui::GetScaledSize(ImVec2(2.f, 2.f));
        log::info(format("X {}, Y {}", v.x, v.y));

        // A button that can go on any toolbar: it starts on the Plugins toolbar, and Customize Toolbars puts it elsewhere
        editor.addMapTool("checkerboard", CheckerboardTool());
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
