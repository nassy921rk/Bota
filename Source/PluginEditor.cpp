#include "PluginEditor.h"
#include "PixelFont.h"

namespace
{
constexpr int kWidth = 900, kHeight = 800;
constexpr int kKnobTop = 596;                // つまみの面の上
constexpr int kGridX = 134, kGridY = 458, kCellW = 30, kCellH = 22, kPitchX = 33, kPitchY = 26, kGroupGap = 8;

int cellX (int step) { return kGridX + step * kPitchX + (step / 4) * kGroupGap; }
int cellY (int stroke) { return kGridY + stroke * kPitchY; }
juce::Rectangle<int> muteArea (int stroke) { return { 16, cellY (stroke), 24, kCellH }; }

// 叩き方ごとの色と、表示の並び(上から HI RIM, HI RING, HI MUTE, LO OPEN, LO MUTE)
std::uint32_t trackColour (int stroke)
{
    constexpr std::uint32_t colours[bota::kNumStrokes] = { colour::trackRim, colour::trackRing, colour::trackMute, colour::trackOpen, colour::trackLoMute };
    return colours[stroke];
}

// マスを押すたびに: なし → ふつう → 強い → 弱い → なし
int nextLevel (int level) { return level == 0 ? 2 : level == 2 ? 3 : level == 3 ? 1 : 0; }
constexpr int kSceneHeight = Scene::kH * 2;   // 風景は 2倍に拡大して表示する

juce::Colour c (std::uint32_t v) { return juce::Colour (v); }

int paramIndex (const char* id)
{
    for (int i = 0; i < bota::kNumParams; ++i)
        if (juce::String (bota::kParams[i].id) == id) return i;
    jassertfalse;
    return 0;
}

// 角を斜めに落とした板
juce::Path chamfer (juce::Rectangle<float> r, float cut)
{
    juce::Path p;
    p.startNewSubPath (r.getX() + cut, r.getY());
    p.lineTo (r.getRight() - cut, r.getY());
    p.lineTo (r.getRight(), r.getY() + cut);
    p.lineTo (r.getRight(), r.getBottom() - cut);
    p.lineTo (r.getRight() - cut, r.getBottom());
    p.lineTo (r.getX() + cut, r.getBottom());
    p.lineTo (r.getX(), r.getBottom() - cut);
    p.lineTo (r.getX(), r.getY() + cut);
    p.closeSubPath();
    return p;
}

void plate (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour face)
{
    g.setColour (juce::Colours::black.withAlpha (0.22f));
    g.fillPath (chamfer (r.translated (0.0f, 3.0f), 8.0f));
    g.setColour (face);
    g.fillPath (chamfer (r, 8.0f));
    juce::Path lower;
    lower.addTriangle (r.getX() + 8.0f, r.getBottom(), r.getRight() - 8.0f, r.getBottom(), r.getRight(), r.getY() + 8.0f);
    g.setColour (juce::Colours::black.withAlpha (0.06f));
    g.fillPath (lower);
}
} // namespace

PolyLook::PolyLook()
{
    setColour (juce::PopupMenu::backgroundColourId, c (colour::menu));
    setColour (juce::PopupMenu::textColourId, c (colour::paper));
    setColour (juce::PopupMenu::headerTextColourId, c (colour::gold));
    setColour (juce::PopupMenu::highlightedBackgroundColourId, c (colour::accent));
    setColour (juce::PopupMenu::highlightedTextColourId, c (colour::paper));
    setColour (juce::BubbleComponent::backgroundColourId, c (colour::menu));
    setColour (juce::BubbleComponent::outlineColourId, c (colour::menu));
    setColour (juce::TooltipWindow::textColourId, c (colour::paper));
}

// 角ばった宝石のようなつまみ(8角形の面ごとに明るさを変える)
void PolyLook::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float position,
                                 float startAngle, float endAngle, juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat();
    const auto centre = bounds.getCentre();
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f - 2.0f;
    const float angle = startAngle + position * (endAngle - startAngle);
    const auto body = slider.findColour (juce::Slider::rotarySliderFillColourId);
    const float dot = radius > 36.0f ? 5.0f : 3.0f;

    for (int i = 0; i <= 10; ++i)
    {
        const float a = startAngle + (endAngle - startAngle) * static_cast<float> (i) / 10.0f;
        const auto p = centre.getPointOnCircumference (radius - 1.0f, a);
        g.setColour (static_cast<float> (i) / 10.0f <= position + 0.001f ? c (colour::accent) : c (colour::ink).withAlpha (0.2f));
        g.fillRect (std::floor (p.x - dot * 0.5f), std::floor (p.y - dot * 0.5f), dot, dot);
    }

    const float outer = radius - dot - 3.0f, inner = outer * 0.62f;
    const auto corner = [&] (float r, int i) { return centre.getPointOnCircumference (r, angle + juce::MathConstants<float>::twoPi * (static_cast<float> (i) + 0.5f) / 8.0f); };

    g.setColour (juce::Colours::black.withAlpha (0.22f));
    juce::Path shadow;
    shadow.addPolygon (centre.translated (0.0f, 4.0f), 8, outer, angle + juce::MathConstants<float>::pi / 8.0f);
    g.fillPath (shadow);

    juce::Path top;
    for (int i = 0; i < 8; ++i)
    {
        const auto a = corner (outer, i), b = corner (outer, i + 1), d = corner (inner, i + 1), e = corner (inner, i);
        const float facing = angle + juce::MathConstants<float>::twoPi * static_cast<float> (i + 1) / 8.0f;
        const float light = std::cos (facing + 0.7f);   // 左上からの光
        juce::Path face;
        face.addQuadrilateral (a.x, a.y, b.x, b.y, d.x, d.y, e.x, e.y);
        g.setColour (light > 0 ? body.brighter (light * 0.5f) : body.darker (-light * 0.5f));
        g.fillPath (face);
        if (i == 0) top.startNewSubPath (e); else top.lineTo (e);
    }
    top.closeSubPath();
    g.setColour (body.brighter (0.12f));
    g.fillPath (top);

    juce::Path pointer;
    const auto tip = centre.getPointOnCircumference (outer * 0.94f, angle);
    const auto left = centre.getPointOnCircumference (outer * 0.3f, angle - 0.55f);
    const auto right = centre.getPointOnCircumference (outer * 0.3f, angle + 0.55f);
    pointer.addTriangle (tip, left, right);
    g.setColour (c (colour::paper));
    g.fillPath (pointer);
}

void PolyLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool highlighted, bool down)
{
    auto face = b.getToggleState() ? c (colour::accent) : c (colour::paper);
    if (highlighted) face = face.darker (0.05f);
    plate (g, b.getLocalBounds().toFloat().reduced (1.0f).withTrimmedBottom (3.0f).translated (0.0f, down ? 2.0f : 0.0f), face);
}

void PolyLook::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool down)
{
    g.setColour (b.getToggleState() ? c (colour::paper) : c (colour::ink));
    pixelfont::draw (g, b.getButtonText(), b.getLocalBounds().withTrimmedBottom (3).translated (0, down ? 2 : 0), 2);
}

void PolyLook::drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box)
{
    plate (g, juce::Rectangle<int> (width, height).toFloat().reduced (1.0f).withTrimmedBottom (3.0f), c (colour::paper));
    g.setColour (c (colour::ink));
    pixelfont::draw (g, box.getText(), juce::Rectangle<int> (width, height - 3), 2);
}

void PolyLook::positionComboBoxText (juce::ComboBox&, juce::Label& label) { label.setBounds (0, 0, 0, 0); }

// 一覧は別ウィンドウにせず、プラグイン画面の中に開く(DAW との相性対策)
juce::PopupMenu::Options PolyLook::getOptionsForComboBoxPopupMenu (juce::ComboBox& box, juce::Label&)
{
    return juce::PopupMenu::Options()
        .withTargetComponent (&box)
        .withParentComponent (box.getParentComponent())
        .withMinimumNumColumns (box.getNumItems() > 6 ? 4 : 1)   // 項目が多い一覧だけ、4列に並べる
        .withMaximumNumColumns (box.getNumItems() > 6 ? 4 : 1)
        .withStandardItemHeight (28);
}

BotaEditor::BotaEditor (BotaProcessor& p) : AudioProcessorEditor (&p), processor (p)
{
    setLookAndFeel (&look);
    addAndMakeVisible (canvas);

    // ── つまみ ──
    addKnob ("fade", { 14, kKnobTop + 26, 120, 120 });
    {
        const char* rows[2][9] = { { "hit", "ring", "length", "bend", "sag", "buzz", "dlyMix", "dlyTime", "dlyFb" },
                                   { "wobble", "haze", "hiss", "chorus", "revMix", "revSize", "tune", "press", "volume" } };
        for (int row = 0; row < 2; ++row)
            for (int col = 0; col < 9; ++col)
                addKnob (rows[row][col], { 156 + col * 80 + 12, kKnobTop + 14 + row * 91, 56, 56 });
    }

    // ── 音色の選択 ──
    {
        auto* menu = presetBox.getRootMenu();
        for (int category = 0; category < bota::kNumCategories; ++category)
        {
            if (category > 0) menu->addColumnBreak();
            menu->addSectionHeader (bota::kCategoryNames[category]);
            for (int i = 0; i < bota::kNumPresets; ++i)
                if (bota::kPresets[i].category == category) menu->addItem (i + 1, bota::kPresets[i].name);
        }
    }
    shownPreset = processor.getCurrentProgram();
    presetBox.setSelectedId (shownPreset + 1, juce::dontSendNotification);
    presetBox.onChange = [this] { if (presetBox.getSelectedId() > 0) processor.loadPreset (presetBox.getSelectedId() - 1); };
    presetBox.setBounds (210, 14, 200, 36);
    canvas.addAndMakeVisible (presetBox);

    previousButton.setButtonText ("<");
    nextButton.setButtonText (">");
    previousButton.setBounds (168, 14, 36, 36);
    nextButton.setBounds (416, 14, 36, 36);
    previousButton.onClick = [this] { processor.stepPreset (-1); };
    nextButton.onClick = [this] { processor.stepPreset (1); };
    previousButton.onRightClick = [this] { showLearnMenu (kLearnActionBase + kPrevPreset); };
    nextButton.onRightClick = [this] { showLearnMenu (kLearnActionBase + kNextPreset); };
    canvas.addAndMakeVisible (previousButton);
    canvas.addAndMakeVisible (nextButton);

    tuningButton.setBounds (462, 14, 110, 36);
    tuningButton.onClick = [this] { processor.toggleTuning(); };
    tuningButton.onRightClick = [this] { showLearnMenu (kLearnActionBase + kToggleTuning); };
    canvas.addAndMakeVisible (tuningButton);

    keysButton.setBounds (580, 14, 150, 36);
    keysButton.onClick = [this] { processor.toggleKeys(); };
    keysButton.onRightClick = [this] { showLearnMenu (kLearnActionBase + kToggleKeys); };
    canvas.addAndMakeVisible (keysButton);
    keysAttachment = std::make_unique<juce::ParameterAttachment> (*processor.state.getParameter ("keys"), [this] (float v)
    {
        keysButton.setButtonText (v > 0.5f ? "KEYS:TUNED" : "KEYS:DRUM");
        keysButton.repaint();
    });
    keysAttachment->sendInitialUpdate();
    tuningAttachment = std::make_unique<juce::ParameterAttachment> (*processor.state.getParameter ("tuning"), [this] (float v)
    {
        tuningButton.setButtonText (v > 0.5f ? "ANEMOIA" : "NORMAL");
        tuningButton.repaint();
    });
    tuningAttachment->sendInitialUpdate();

    learnButton.setButtonText ("MIDI LEARN");
    learnButton.setBounds (742, 14, 146, 36);
    learnButton.onClick = [this] { setLearnMode (! learnMode); };
    canvas.addAndMakeVisible (learnButton);

    targets.push_back ({ kLearnActionBase + kPrevPreset, previousButton.getBounds() });
    targets.push_back ({ kLearnActionBase + kNextPreset, nextButton.getBounds() });
    targets.push_back ({ kLearnActionBase + kToggleTuning, tuningButton.getBounds() });
    targets.push_back ({ kLearnActionBase + kToggleKeys, keysButton.getBounds() });


    // ── リズムパターン(風景の下の帯) ──
    {
        auto* menu = patternBox.getRootMenu();
        for (int category = 0; category < bota::kNumPatternCategories; ++category)
        {
            if (category > 0 && category % 2 == 0) menu->addColumnBreak();   // 1列に2分類ずつ(4列)
            menu->addSectionHeader (bota::kPatternCategoryNames[category]);
            for (int i = 0; i < bota::kNumPatterns; ++i)
                if (bota::kPatterns[i].category == category) menu->addItem (i + 1, bota::kPatterns[i].name);
        }
    }
    shownPattern = processor.getCurrentPattern();
    patternBox.setSelectedId (shownPattern + 1, juce::dontSendNotification);
    patternBox.onChange = [this] { if (patternBox.getSelectedId() > 0) processor.loadPattern (patternBox.getSelectedId() - 1); };
    patternBox.setBounds (240, 408, 190, 36);
    canvas.addAndMakeVisible (patternBox);

    const auto setupButton = [this] (juce::TextButton& b, const char* text, juce::Rectangle<int> area) { b.setButtonText (text); b.setBounds (area); canvas.addAndMakeVisible (b); };
    setupButton (clearButton, "CLEAR", { 16, 408, 84, 36 });
    setupButton (resetButton, "RESET", { 106, 408, 84, 36 });
    setupButton (patPrevButton, "<", { 200, 408, 36, 36 });
    setupButton (patNextButton, ">", { 434, 408, 36, 36 });
    setupButton (midiDragButton, "DRAG MIDI", { 574, 408, 120, 36 });
    setupButton (playButton, "PLAY", { 700, 408, 88, 36 });
    setupButton (seqButton, "SEQ ON", { 796, 408, 94, 36 });
    midiDragButton.setTooltip ("Drag into a DAW track. Click to save to the desktop.");
    midiDragButton.makeFile = [this] { return processor.exportPatternMidi (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Bota")); };
    midiDragButton.onClick = [this]
    {
        const auto file = processor.exportPatternMidi (juce::File::getSpecialLocation (juce::File::userDesktopDirectory));
        midiDragButton.setButtonText (file.existsAsFile() ? "SAVED" : "FAILED");
        juce::Component::SafePointer<juce::TextButton> safe (&midiDragButton);
        juce::Timer::callAfterDelay (1500, [safe] { if (safe != nullptr) safe->setButtonText ("DRAG MIDI"); });
    };
    clearButton.onClick = [this] { processor.clearPattern(); canvas.repaint(); };
    resetButton.onClick = [this] { processor.loadPattern (processor.getCurrentPattern()); canvas.repaint(); };
    patPrevButton.onClick = [this] { processor.stepPattern (-1); };
    patNextButton.onClick = [this] { processor.stepPattern (1); };
    patPrevButton.onRightClick = [this] { showLearnMenu (kLearnActionBase + kPrevPattern); };
    patNextButton.onRightClick = [this] { showLearnMenu (kLearnActionBase + kNextPattern); };
    playButton.onRightClick = [this] { showLearnMenu (kLearnActionBase + kTogglePlay); };
    playButton.onClick = [this] { processor.togglePlay(); };
    seqButton.onClick = [this]
    {
        auto* seq = processor.state.getParameter ("seqSound");
        seq->beginChangeGesture();
        seq->setValueNotifyingHost (seq->getValue() > 0.5f ? 0.0f : 1.0f);
        seq->endChangeGesture();
    };
    playAttachment = std::make_unique<juce::ParameterAttachment> (*processor.state.getParameter ("play"), [this] (float v)
    {
        playButton.setToggleState (v > 0.5f, juce::dontSendNotification);
        playButton.setButtonText (v > 0.5f ? "STOP" : "PLAY");
        playButton.repaint();
    });
    playAttachment->sendInitialUpdate();
    seqAttachment = std::make_unique<juce::ParameterAttachment> (*processor.state.getParameter ("seqSound"), [this] (float v)
    {
        seqButton.setButtonText (v > 0.5f ? "SEQ ON" : "SEQ OFF");
        seqButton.setToggleState (v < 0.5f, juce::dontSendNotification);   // 切れているときに色が付く
        seqButton.repaint();
    });
    seqAttachment->sendInitialUpdate();

    for (auto* t : bota::kStepTypeNames) stepBox.addItem (t, stepBox.getNumItems() + 1);
    for (int n = 1; n <= bota::kNumSteps; ++n)
    {
        if (n > 1 && (n - 1) % 4 == 0) lenBox.getRootMenu()->addColumnBreak();
        lenBox.addItem (juce::String (n), n);
    }
    stepBox.setBounds (700, 466, 88, 30);
    lenBox.setBounds (800, 466, 90, 30);
    canvas.addAndMakeVisible (stepBox);
    canvas.addAndMakeVisible (lenBox);
    stepAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.state, "stepType", stepBox);
    lenAttachment  = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.state, "patLen", lenBox);

    addKnob ("swing", { 710, 506, 46, 46 });
    addKnob ("loose", { 774, 506, 46, 46 });
    addKnob ("tempo", { 838, 506, 46, 46 });

    targets.push_back ({ kLearnActionBase + kPrevPattern, patPrevButton.getBounds() });
    targets.push_back ({ kLearnActionBase + kNextPattern, patNextButton.getBounds() });
    targets.push_back ({ kLearnActionBase + kTogglePlay, playButton.getBounds() });

    overlay.setBounds (0, 0, kWidth, kHeight);
    canvas.addChildComponent (overlay);
    learnButton.setAlwaysOnTop (true);

    for (int i = 0; i < bota::kNumStrokes; ++i) seenStrikes[static_cast<size_t> (i)] = processor.strikeSeen[static_cast<size_t> (i)].load();
    renderScene();
    setResizable (true, true);
    setResizeLimits (kWidth * 3 / 4, kHeight * 3 / 4, kWidth * 2, kHeight * 2);
    getConstrainer()->setFixedAspectRatio (static_cast<double> (kWidth) / kHeight);
    setSize (kWidth, kHeight);
    startTimerHz (30);
}

BotaEditor::~BotaEditor()
{
    stopTimer();
    letGo();
    processor.setLearnTarget (-1);
    juce::PopupMenu::dismissAllActiveMenus();
    setLookAndFeel (nullptr);
}

void BotaEditor::addKnob (const char* id, juce::Rectangle<int> area)
{
    auto knob = std::make_unique<Knob>();
    knob->param = paramIndex (id);
    const auto& info = bota::kParams[knob->param];
    auto& slider = knob->slider;

    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    slider.setColour (juce::Slider::rotarySliderFillColourId, c (juce::String (id) == "fade" ? colour::knobFade : colour::knob));
    slider.setBounds (area);
    canvas.addAndMakeVisible (slider);
    knob->attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.state, id, slider);
    slider.setPopupDisplayEnabled (true, true, &canvas);
    slider.setDoubleClickReturnValue (true, static_cast<double> (info.def));

    const int index = knob->param;
    if (juce::String (id) == "tempo") tempoKnob = knob.get();
    slider.onRightClick = [this, index] { showLearnMenu (index); };
    knob->caption = { area.getCentreX() - 46, area.getBottom() + 3, 92, 16 };
    targets.push_back ({ index, area.getUnion (knob->caption.reduced (6, 0)) });
    knobs.push_back (std::move (knob));
}

// ───────────── 太鼓をたたく ─────────────
int BotaEditor::strokeAtPoint (juce::Point<float> p) const
{
    if (p.y < 0.0f || p.y >= static_cast<float> (kSceneHeight)) return -1;
    return scene.strokeAt (p * 0.5f);
}

void BotaEditor::beginPress (juce::Point<float> origin)
{
    if (pressing) return;
    auto* parameter = processor.state.getParameter ("press");
    pressBase = parameter->getValue();
    pressOrigin = origin;
    pressing = true;
    parameter->beginChangeGesture();
}

void BotaEditor::endPress()
{
    if (! pressing) return;
    auto* parameter = processor.state.getParameter ("press");
    parameter->setValueNotifyingHost (pressBase);
    parameter->endChangeGesture();
    pressing = false;
}

void BotaEditor::touchDown (juce::Point<float> p)
{
    heldStroke = strokeAtPoint (p);
    if (heldStroke < 0) return;
    processor.strikeFromUi (heldStroke);
    if (heldStroke == bota::kLoOpen) beginPress (p);
}

void BotaEditor::touchDrag (juce::Point<float> p)
{
    hoverStroke = strokeAtPoint (p);
    if (pressing)   // 低い太鼓を叩いたまま上へ = 手のひらで押す
    {
        const float amount = pressBase + (pressOrigin.y - p.y) / 110.0f;
        processor.state.getParameter ("press")->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, amount));
        return;
    }
    if (hoverStroke == heldStroke) return;
    heldStroke = hoverStroke;
    if (heldStroke < 0) return;
    processor.strikeFromUi (heldStroke);
    if (heldStroke == bota::kLoOpen) beginPress (p);
}

void BotaEditor::hoverAt (juce::Point<float> p)
{
    const int stroke = strokeAtPoint (p);
    if (stroke != hoverStroke) { hoverStroke = stroke; canvas.repaint(); }
}

void BotaEditor::letGo()
{
    endPress();
    heldStroke = -1;
}

// ───────────── リズムパターンの格子 ─────────────
bool BotaEditor::cellAt (juce::Point<float> p, int& stroke, int& step) const
{
    stroke = step = -1;
    for (int t = 0; t < bota::kNumStrokes; ++t)
        for (int n = 0; n < bota::kNumSteps; ++n)
            if (juce::Rectangle<float> (static_cast<float> (cellX (n)) - 1.5f, static_cast<float> (cellY (t)) - 2.0f,
                                        static_cast<float> (kCellW) + 3.0f, static_cast<float> (kCellH) + 4.0f).contains (p))
            { stroke = t; step = n; return true; }
    return false;
}

bool BotaEditor::muteAt (juce::Point<float> p, int& stroke) const
{
    for (int t = 0; t < bota::kNumStrokes; ++t)
        if (muteArea (t).toFloat().expanded (2.0f).contains (p)) { stroke = t; return true; }
    return false;
}

void BotaEditor::gridDown (const juce::MouseEvent& e)
{
    int stroke = -1, step = -1;
    if (muteAt (e.position, stroke))
    {
        processor.setMuted (stroke, ! processor.isMuted (stroke));
        canvas.repaint();
        return;
    }
    if (! cellAt (e.position, stroke, step)) return;
    paintValue = e.mods.isPopupMenu() ? 0 : nextLevel (processor.getStep (stroke, step));
    processor.setStep (stroke, step, paintValue);
    lastStroke = stroke; lastStep = step;
    gridPainting = true;
    canvas.repaint();
}

void BotaEditor::gridDrag (const juce::MouseEvent& e)
{
    int stroke = -1, step = -1;
    if (! gridPainting || ! cellAt (e.position, stroke, step)) return;
    if (stroke == lastStroke && step == lastStep) return;
    processor.setStep (stroke, step, paintValue);
    lastStroke = stroke; lastStep = step;
    canvas.repaint();
}

void BotaEditor::canvasDown (const juce::MouseEvent& e)
{
    if (e.position.y < static_cast<float> (kSceneHeight)) touchDown (e.position);
    else gridDown (e);
}

void BotaEditor::canvasDrag (const juce::MouseEvent& e)
{
    if (gridPainting) gridDrag (e);
    else touchDrag (e.position);
}

void BotaEditor::canvasUp()
{
    gridPainting = false;
    lastStroke = lastStep = -1;
    letGo();
}

// ───────────── MIDI LEARN ─────────────
void BotaEditor::setLearnMode (bool shouldLearn)
{
    learnMode = shouldLearn;
    processor.setLearnTarget (-1);
    waitingFor = -1;
    messageTicks = 0;
    learnButton.setButtonText (learnMode ? "DONE" : "MIDI LEARN");
    learnButton.setToggleState (learnMode, juce::dontSendNotification);
    overlay.setInterceptsMouseClicks (learnMode, false);
    overlay.setVisible (learnMode);
    overlay.toFront (false);
    canvas.repaint();
}

juce::String BotaEditor::targetName (int target) const
{
    if (target >= kLearnActionBase) return kActionNames[target - kLearnActionBase];
    return bota::kParams[target].label;
}

void BotaEditor::showLearnMenu (int target)
{
    const bool isAction = target >= kLearnActionBase;
    const int assigned = isAction ? processor.getMidiMap().noteFor (target - kLearnActionBase) : processor.getMidiMap().ccFor (target);
    juce::String header = targetName (target);
    if (assigned >= 0) header << (isAction ? "  (" + MidiMap::noteName (assigned) + ")" : "  (CC " + juce::String (assigned) + ")");

    juce::PopupMenu menu;
    menu.setLookAndFeel (&look);
    menu.addSectionHeader (header);
    menu.addItem (1, "midi learn");
    menu.addItem (2, "remove assignment", assigned >= 0);
    menu.addSeparator();
    menu.addItem (3, "reset all assignments");

    juce::Component::SafePointer<BotaEditor> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withParentComponent (&canvas).withMousePosition(),
                        [safe, target, isAction] (int result)
                        {
                            if (safe == nullptr) return;
                            if (result == 1) safe->processor.setLearnTarget (target);
                            if (result == 2)
                            {
                                if (isAction) safe->processor.getMidiMap().removeNote (target - kLearnActionBase);
                                else          safe->processor.getMidiMap().remove (target);
                            }
                            if (result == 3) safe->processor.getMidiMap().clear();
                        });
}

void BotaEditor::overlayClicked (const juce::MouseEvent& e)
{
    for (const auto& target : targets)
        if (target.area.contains (e.getPosition()))
        {
            if (e.mods.isPopupMenu()) { showLearnMenu (target.target); return; }
            processor.setLearnTarget (target.target);
            messageTicks = 0;
            return;
        }
}

void BotaEditor::paintOverlay (juce::Graphics& g)
{
    const float pulse = 0.5f + 0.5f * std::sin (time * 7.0f);
    for (const auto& target : targets)
    {
        const bool waiting = target.target == waitingFor;
        if (! waiting && ! learnMode) continue;
        const auto path = chamfer (target.area.toFloat(), 8.0f);
        if (waiting)
        {
            g.setColour (c (colour::accent).withAlpha (0.15f + 0.25f * pulse));
            g.fillPath (path);
        }
        g.setColour (c (colour::accent).withAlpha (waiting ? 1.0f : 0.65f));
        g.strokePath (path, juce::PathStrokeType (waiting ? 3.0f : 1.5f));
    }
}

juce::String BotaEditor::statusText() const
{
    if (waitingFor >= kLearnActionBase) return targetName (waitingFor) + ": HIT A PAD";
    if (waitingFor >= 0)                return targetName (waitingFor) + ": TURN A KNOB";
    if (messageTicks > 0 && assignedTarget >= 0)
    {
        auto& map = const_cast<BotaProcessor&> (processor).getMidiMap();
        if (assignedTarget >= kLearnActionBase)
            return targetName (assignedTarget) + " = " + MidiMap::noteName (map.noteFor (assignedTarget - kLearnActionBase));
        return targetName (assignedTarget) + " = CC " + juce::String (map.ccFor (assignedTarget));
    }
    if (learnMode) return "CLICK A KNOB OR BUTTON";
    if (hoverStroke >= 0) return bota::kStrokeNames[hoverStroke];
    return juce::String();
}

// ───────────── 描画 ─────────────
void BotaEditor::paint (juce::Graphics& g) { g.fillAll (c (colour::panel)); }

void BotaEditor::paintCanvas (juce::Graphics& g)
{
    g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);   // ドットをぼかさない
    g.drawImage (sceneImage, 0, 0, kWidth, kSceneHeight, 0, 0, Scene::kW, Scene::kH);

    // 名前
    g.setColour (c (colour::ink).withAlpha (0.55f));
    pixelfont::draw (g, "BOTA", { 25, 19, 240, 38 }, 5, -1);
    g.setColour (c (colour::paper));
    pixelfont::draw (g, "BOTA", { 22, 16, 240, 38 }, 5, -1);
    pixelfont::draw (g, "ANEMOIA", { 24, 58, 200, 14 }, 2, -1);

    const auto status = statusText();
    if (status.isNotEmpty())
    {
        const int w = pixelfont::width (status, 2) + 36;
        const juce::Rectangle<int> area (kWidth / 2 - w / 2, 62, w, 30);
        plate (g, area.toFloat(), c (colour::menu));
        g.setColour (c (colour::paper));
        pixelfont::draw (g, status, area, 2);
    }

    // 下の面(上のふちは斜めの面が並ぶ)
    g.setColour (c (colour::panel));
    g.fillRect (0, kSceneHeight, kWidth, kHeight - kSceneHeight);
    g.setColour (c (colour::panelShade));
    g.fillRect (0, kKnobTop - 6, kWidth, 3);   // リズムパターンの帯と、つまみの面の境目
    for (int i = 0; i < 15; ++i)
    {
        const float x = static_cast<float> (i) * 60.0f, y = static_cast<float> (kSceneHeight);
        juce::Path t;
        t.addTriangle (x, y, x + 60.0f, y, x + (i % 2 == 0 ? 18.0f : 42.0f), y + 9.0f);
        g.setColour (c (colour::panelShade));
        g.fillPath (t);
    }

    paintSequencer (g);

    for (const auto& knob : knobs)
    {
        const int cc = processor.getMidiMap().ccFor (knob->param);
        g.setColour (c (cc >= 0 ? colour::accent : colour::ink));
        juce::String label (bota::kParams[knob->param].label);
        if (knob.get() == tempoKnob && shownFollow)   // DAW が動いているときは、DAW のテンポを表示する
        {
            label = "DAW " + juce::String (shownHostBpm);
            g.setColour (c (colour::accent));
        }
        pixelfont::draw (g, cc >= 0 && learnMode ? "CC " + juce::String (cc) : label, knob->caption, 2);
    }
}

void BotaEditor::paintSequencer (juce::Graphics& g)
{
    const int length = juce::jlimit (1, bota::kNumSteps, juce::roundToInt (processor.state.getRawParameterValue ("patLen")->load()) + 1);

    // 状態の表示(DAW に合わせている / 自分の時計で動いている / 止まっている)
    {
        const bool freeRun = processor.state.getRawParameterValue ("play")->load() > 0.5f;
        const juce::String text = shownFollow ? "DAW SYNC" : freeRun ? "FREE RUN" : "STOPPED";
        g.setColour (c (shownFollow || freeRun ? colour::accent : colour::ink).withAlpha (shownFollow || freeRun ? 1.0f : 0.55f));
        pixelfont::draw (g, text, { 478, 408, 96, 36 }, 2);
    }

    for (int t = 0; t < bota::kNumStrokes; ++t)
    {
        const bool muted = processor.isMuted (t);
        const auto colourOfTrack = c (trackColour (t));

        // ミュートの札(押すと、その叩き方が鳴らなくなる)
        plate (g, muteArea (t).toFloat().withTrimmedBottom (2.0f), muted ? c (colour::ink).withAlpha (0.75f) : colourOfTrack);
        g.setColour (muted ? c (colour::paper) : c (colour::ink));
        pixelfont::draw (g, "M", muteArea (t).withTrimmedBottom (2), 2);

        g.setColour (c (colour::ink).withAlpha (muted ? 0.4f : 1.0f));
        pixelfont::draw (g, bota::kStrokeNames[t], { 46, cellY (t), 84, kCellH }, 2, -1);

        for (int n = 0; n < bota::kNumSteps; ++n)
        {
            const int level = processor.getStep (t, n);
            const auto cell = juce::Rectangle<float> (static_cast<float> (cellX (n)), static_cast<float> (cellY (t)),
                                                      static_cast<float> (kCellW), static_cast<float> (kCellH));
            const float outside = n < length ? 1.0f : 0.4f;   // パターンの長さより後ろは、うすく

            g.setColour (c (((n / 4) % 2) == 0 ? colour::gridEmpty : colour::gridEmptyB).withAlpha (outside));
            g.fillRect (cell);
            if (level > 0)
            {
                // 弱い音は小さく、ふつうは少し小さく、強い音はマスいっぱいに
                const auto size = level == 1 ? juce::Point<float> (8.0f, 6.0f) : level == 2 ? juce::Point<float> (3.0f, 2.0f) : juce::Point<float> (0.0f, 0.0f);
                g.setColour (colourOfTrack.withAlpha (outside * (muted ? 0.35f : 1.0f)));
                g.fillRect (cell.reduced (size.x, size.y));
                if (level == 3)
                {
                    g.setColour (c (colour::paper).withAlpha (0.9f * outside));
                    g.fillRect (cell.getX() + 3.0f, cell.getY() + 3.0f, 4.0f, 4.0f);   // 強い音の目印
                }
            }
        }
    }

    // いま鳴っているステップ
    for (int n = 0; n < bota::kNumSteps; ++n)
    {
        const bool now = n == shownStep;
        g.setColour (now ? c (colour::gridLed) : c (colour::ink).withAlpha (0.12f));
        g.fillRect (cellX (n), 447, kCellW, 5);
    }

    // 右の列の小さな見出し
    g.setColour (c (colour::ink));
    pixelfont::draw (g, "STEP", { 700, 450, 88, 14 }, 2);
    pixelfont::draw (g, "LEN", { 800, 450, 90, 14 }, 2);
}

void BotaEditor::resized()
{
    canvas.setBounds (0, 0, kWidth, kHeight);
    canvas.setTransform (juce::AffineTransform::scale (static_cast<float> (getWidth()) / kWidth,
                                                       static_cast<float> (getHeight()) / kHeight));
}

void BotaEditor::refreshActionTexts()
{
    auto& map = processor.getMidiMap();
    const auto note = [&map] (int action) { const int n = map.noteFor (action); return n >= 0 ? "NOTE " + MidiMap::noteName (n) : juce::String(); };
    previousButton.setTooltip (note (kPrevPreset));
    nextButton.setTooltip (note (kNextPreset));
    tuningButton.setTooltip (note (kToggleTuning));
    keysButton.setTooltip (note (kToggleKeys));
}

void BotaEditor::renderScene()
{
    Scene::State s;
    s.time = time;
    s.fade = processor.state.getRawParameterValue ("fade")->load();
    s.press = processor.pressShown.load (std::memory_order_relaxed);
    s.highLevel = juce::jlimit (0.0f, 1.0f, processor.highLevel.load (std::memory_order_relaxed) * 2.0f);
    s.lowLevel = juce::jlimit (0.0f, 1.0f, processor.lowLevel.load (std::memory_order_relaxed) * 2.0f);
    s.flash = flash;
    s.hover = hoverStroke;
    sceneImage = scene.render (s);
}

void BotaEditor::timerCallback()
{
    time += 1.0f / 30.0f;

    // 叩かれたら光らせて、すぐ戻す
    for (size_t i = 0; i < flash.size(); ++i)
    {
        const int count = processor.strikeSeen[i].load (std::memory_order_relaxed);
        if (count != seenStrikes[i]) { seenStrikes[i] = count; flash[i] = 1.0f; }
        else flash[i] = flash[i] < 0.03f ? 0.0f : flash[i] * 0.78f;
    }

    // 音色が別の場所(矢印や DAW)で変わったときだけ一覧を合わせる
    const int preset = processor.getCurrentProgram();
    if (preset != shownPreset)
    {
        shownPreset = preset;
        presetBox.setSelectedId (preset + 1, juce::dontSendNotification);
    }

    // パターンが別の場所(矢印・DAW・MIDI)で変わったときだけ一覧を合わせる
    const int pattern = processor.getCurrentPattern();
    if (pattern != shownPattern)
    {
        shownPattern = pattern;
        patternBox.setSelectedId (pattern + 1, juce::dontSendNotification);
    }

    // いまのステップと DAW との同期状態
    {
        const int step = processor.shownStep.load (std::memory_order_relaxed);
        const bool follow = processor.followingHost.load (std::memory_order_relaxed);
        const int bpm = juce::roundToInt (processor.hostTempo.load (std::memory_order_relaxed));
        const bool changed = follow != shownFollow || (follow && bpm != shownHostBpm);
        shownStep = step; shownFollow = follow; shownHostBpm = bpm;
        if (tempoKnob != nullptr) tempoKnob->slider.setAlpha (follow ? 0.45f : 1.0f);   // DAW に従っているときは、TEMPO は効かない
        if (changed) canvas.repaint();
    }

    const int waiting = processor.getLearnTarget();
    const int mapVersion = processor.getMidiMap().getVersion();
    bool redrawAll = false;
    if (waiting != waitingFor)
    {
        if (waiting < 0 && waitingFor >= 0)
        {
            const bool assigned = waitingFor >= kLearnActionBase ? processor.getMidiMap().noteFor (waitingFor - kLearnActionBase) >= 0
                                                                 : processor.getMidiMap().ccFor (waitingFor) >= 0;
            if (assigned) { assignedTarget = waitingFor; messageTicks = 90; }
        }
        waitingFor = waiting;
        overlay.setVisible (learnMode || waitingFor >= 0);
        overlay.toFront (false);
        redrawAll = true;
    }
    if (mapVersion != shownMapVersion) { shownMapVersion = mapVersion; refreshActionTexts(); redrawAll = true; }
    if (messageTicks > 0 && --messageTicks == 0) redrawAll = true;
    if (overlay.isVisible()) overlay.repaint();

    renderScene();
    if (redrawAll) canvas.repaint();
    else           canvas.repaint (0, 0, kWidth, kKnobTop - 6);   // 風景とリズムパターンの帯(ステップの光が動く)
}
