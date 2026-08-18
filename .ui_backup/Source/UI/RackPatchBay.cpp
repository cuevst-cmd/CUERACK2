#include "RackPatchBay.h"

#include <algorithm>
#include <cmath>

namespace cue
{

RackPatchBay::RackPatchBay()
{
    setInterceptsMouseClicks (false, false);
    setOpaque (true);
    visibleFlowIndices.fill (-1);
    hiddenFlowIndices.fill (-1);
    flowIndices.fill (-1);
    rowCentres.fill (-100000.0f);
}

void RackPatchBay::setStages (std::vector<Stage> newStages)
{
    stageCount = juce::jmin (maxStages, (int) newStages.size());
    for (int i = 0; i < maxStages; ++i)
        stages[(size_t) i] = i < stageCount ? std::move (newStages[(size_t) i]) : Stage {};

    visibleFlowIndices.fill (-1);
    hiddenFlowIndices.fill (-1);
    flowIndices.fill (-1);
    rowCentres.fill (-100000.0f);
    for (auto& label : orderLabels)
        label.clear();
    visibleFlowCount = hiddenFlowCount = flowCount = 0;
    rebuildGeometry();
    repaint();
}

void RackPatchBay::setFlow (const juce::StringArray& visibleOrder,
                            const juce::StringArray& completeOrder)
{
    std::array<int, maxStages> nextVisible, nextHidden;
    nextVisible.fill (-1);
    nextHidden.fill (-1);
    int nextVisibleCount = 0, nextHiddenCount = 0;

    const auto appendUnique = [this] (const juce::StringArray& ids,
                                      std::array<int, maxStages>& destination,
                                      int& destinationCount,
                                      const std::array<int, maxStages>* excluded,
                                      int excludedCount)
    {
        for (const auto& id : ids)
        {
            const auto index = findStage (id);
            if (index < 0 || destinationCount >= maxStages)
                continue;

            bool duplicate = false;
            for (int i = 0; i < destinationCount; ++i)
                duplicate = duplicate || destination[(size_t) i] == index;
            for (int i = 0; i < excludedCount; ++i)
                duplicate = duplicate || (*excluded)[(size_t) i] == index;

            if (! duplicate)
                destination[(size_t) destinationCount++] = index;
        }
    };

    appendUnique (visibleOrder, nextVisible, nextVisibleCount, nullptr, 0);
    appendUnique (completeOrder, nextHidden, nextHiddenCount,
                  &nextVisible, nextVisibleCount);

    auto changed = nextVisibleCount != visibleFlowCount || nextHiddenCount != hiddenFlowCount;
    for (int i = 0; i < nextVisibleCount && ! changed; ++i)
        changed = nextVisible[(size_t) i] != visibleFlowIndices[(size_t) i];
    for (int i = 0; i < nextHiddenCount && ! changed; ++i)
        changed = nextHidden[(size_t) i] != hiddenFlowIndices[(size_t) i];

    if (! changed)
        return;

    visibleFlowIndices = nextVisible;
    hiddenFlowIndices = nextHidden;
    visibleFlowCount = nextVisibleCount;
    hiddenFlowCount = nextHiddenCount;
    refreshEffectiveFlow();
}

void RackPatchBay::setRowPositions (const juce::StringArray& visibleOrder,
                                    const std::vector<float>& newRowCentres)
{
    rowCentres.fill (-100000.0f);
    const auto count = juce::jmin (visibleOrder.size(), (int) newRowCentres.size());
    for (int i = 0; i < count; ++i)
        if (const auto stageIndex = findStage (visibleOrder[i]); stageIndex >= 0)
            rowCentres[(size_t) stageIndex] = newRowCentres[(size_t) i];

    rebuildGeometry();
    repaint();
}

void RackPatchBay::setScrollOffset (float contentY)
{
    if (std::abs (contentY - scrollOffset) < 0.25f)
        return;

    scrollOffset = contentY;
    rebuildGeometry();
    repaint();
}

void RackPatchBay::refreshEffectiveFlow()
{
    std::array<int, maxStages> nextFlow;
    nextFlow.fill (-1);
    int nextCount = 0;

    for (int i = 0; i < visibleFlowCount; ++i)
    {
        const auto index = visibleFlowIndices[(size_t) i];
        if (stages[(size_t) index].inlineSignal)
            nextFlow[(size_t) nextCount++] = index;
    }

    auto changed = nextCount != flowCount;
    for (int i = 0; i < nextCount && ! changed; ++i)
        changed = nextFlow[(size_t) i] != flowIndices[(size_t) i];
    if (! changed)
        return;

    flowIndices = nextFlow;
    flowCount = nextCount;
    for (auto& label : orderLabels)
        label.clear();

    for (int i = 0; i < flowCount; ++i)
    {
        const auto stageIndex = flowIndices[(size_t) i];
        orderLabels[(size_t) stageIndex] = juce::String (i + 1);
    }

    for (int i = 0; i < visibleFlowCount; ++i)
    {
        const auto stageIndex = visibleFlowIndices[(size_t) i];
        if (! stages[(size_t) stageIndex].inlineSignal)
            orderLabels[(size_t) stageIndex] = "T";
    }

    rewireEnergy = 1.0f;
    rebuildGeometry();
    repaint();
}

void RackPatchBay::tick (float outputLevel, bool rackEnabled, float rackMix01) noexcept
{
    const auto nowMs = juce::Time::getMillisecondCounterHiRes();
    const auto dt = lastTickMs > 0.0
        ? (float) juce::jlimit (0.0, 0.10, (nowMs - lastTickMs) * 0.001)
        : 1.0f / 30.0f;
    lastTickMs = nowMs;

    const auto levelTarget = juce::jlimit (0.0f, 1.0f, outputLevel);
    const auto levelSeconds = levelTarget > smoothedLevel ? 0.045f : 0.20f;
    smoothedLevel += (levelTarget - smoothedLevel)
                     * (1.0f - std::exp (-dt / levelSeconds));

    const auto rackTarget = rackEnabled ? juce::jlimit (0.0f, 1.0f, rackMix01) : 0.0f;
    smoothedRackAmount += (rackTarget - smoothedRackAmount)
                          * (1.0f - std::exp (-dt / 0.12f));

    const auto speed = 0.30f + 0.90f * smoothedLevel + 0.28f * smoothedRackAmount;
    animationPhase = std::fmod (animationPhase + dt * speed, 1.0f);
    rewireEnergy *= std::exp (-dt / 0.36f);
    refreshEffectiveFlow();

    if (isShowing())
        repaint();
}

void RackPatchBay::resized()
{
    rebuildGeometry();
}

int RackPatchBay::findStage (const juce::String& id) const noexcept
{
    for (int i = 0; i < stageCount; ++i)
        if (stages[(size_t) i].id == id)
            return i;
    return -1;
}

bool RackPatchBay::isStagePowered (int index) const noexcept
{
    if (index < 0 || index >= stageCount)
        return false;

    const auto* power = stages[(size_t) index].power;
    return power == nullptr || power->load (std::memory_order_relaxed) > 0.5f;
}

juce::Point<float> RackPatchBay::pointOnCable (const Cable& cable, float t) noexcept
{
    t = juce::jlimit (0.0f, 1.0f, t);
    const auto inverse = 1.0f - t;
    const auto a = inverse * inverse * inverse;
    const auto b = 3.0f * inverse * inverse * t;
    const auto c = 3.0f * inverse * t * t;
    const auto d = t * t * t;
    return { a * cable.start.x + b * cable.control1.x + c * cable.control2.x + d * cable.end.x,
             a * cable.start.y + b * cable.control1.y + c * cable.control2.y + d * cable.end.y };
}

void RackPatchBay::rebuildGeometry()
{
    cableCount = 0;
    for (auto& geometry : stageGeometry)
        geometry = {};
    for (auto& cable : cables)
        cable.path.clear();

    const auto width = (float) getWidth();
    const auto height = (float) getHeight();
    if (stageCount <= 0 || width < 88.0f || height < 80.0f)
        return;

    for (int i = 0; i < stageCount; ++i)
    {
        if (rowCentres[(size_t) i] < -50000.0f)
            continue;

        const auto centreY = rowCentres[(size_t) i] - scrollOffset;
        auto& geometry = stageGeometry[(size_t) i];
        geometry.visible = true;
        geometry.monitorTap = ! stages[(size_t) i].inlineSignal;
        geometry.plate = { 7.0f, centreY - 21.0f, width - 10.0f, 42.0f };
        geometry.inputJack = { 17.0f, centreY };
        geometry.outputJack = { width - 3.0f, centreY };
    }

    const auto addCable = [this, width] (juce::Point<float> start,
                                         juce::Point<float> end,
                                         juce::Colour colour)
    {
        if (cableCount >= maxCables)
            return;

        const auto cableIndex = cableCount++;
        auto& cable = cables[(size_t) cableIndex];
        cable.colour = colour;
        cable.path.clear();
        cable.path.startNewSubPath (start);
        const auto deltaY = end.y - start.y;
        const auto side = cableIndex % 2 == 0 ? -1.0f : 1.0f;
        const auto bow = 9.0f + 4.0f * (float) (cableIndex % 3);
        cable.start = start;
        cable.control1 = { juce::jlimit (5.0f, width - 5.0f, start.x + side * bow),
                           start.y + deltaY * 0.38f };
        cable.control2 = { juce::jlimit (5.0f, width - 5.0f, end.x + side * bow),
                           end.y - deltaY * 0.38f };
        cable.end = end;
        cable.path.cubicTo (cable.control1.x, cable.control1.y,
                            cable.control2.x, cable.control2.y, end.x, end.y);
    };

    if (flowCount == 0)
    {
        inputJack = { 17.0f, 34.0f };
        outputJack = { 17.0f, height - 34.0f };
        addCable (inputJack, outputJack, colours::cueBlue);
        return;
    }

    const auto firstGeometry = stageGeometry[(size_t) flowIndices[0]];
    const auto lastGeometry = stageGeometry[(size_t) flowIndices[(size_t) (flowCount - 1)]];
    inputJack = { 17.0f, firstGeometry.inputJack.y - 54.0f };
    outputJack = { 17.0f, lastGeometry.inputJack.y + 54.0f };

    auto previous = inputJack;
    auto previousColour = colours::cueBlue;
    for (int position = 0; position < flowCount; ++position)
    {
        const auto stageIndex = flowIndices[(size_t) position];
        const auto& geometry = stageGeometry[(size_t) stageIndex];
        addCable (previous, geometry.inputJack, previousColour);
        previous = geometry.outputJack;
        previousColour = stages[(size_t) stageIndex].accent;
    }
    addCable (previous, outputJack, previousColour);

    // Any future non-inline display receives a monitor tap from the latest
    // upstream signal stage without changing the serial route.
    auto tapSource = inputJack;
    for (int i = 0; i < visibleFlowCount; ++i)
    {
        const auto stageIndex = visibleFlowIndices[(size_t) i];
        const auto& geometry = stageGeometry[(size_t) stageIndex];
        if (stages[(size_t) stageIndex].inlineSignal)
            tapSource = geometry.outputJack;
        else if (geometry.visible)
            addCable (tapSource, geometry.inputJack, stages[(size_t) stageIndex].accent);
    }
}

void RackPatchBay::drawJack (juce::Graphics& g, juce::Point<float> point,
                             juce::Colour accent, float alpha, bool connected) const
{
    g.setColour (colours::line.withAlpha (0.92f * alpha));
    g.fillEllipse (point.x - 5.2f, point.y - 5.2f, 10.4f, 10.4f);
    g.setColour (accent.withAlpha (0.92f * alpha));
    g.fillEllipse (point.x - 3.35f, point.y - 3.35f, 6.7f, 6.7f);
    g.setColour (colours::bg.withAlpha (0.98f * alpha));
    g.fillEllipse (point.x - 2.25f, point.y - 2.25f, 4.5f, 4.5f);

    if (connected)
    {
        g.setColour (accent.withAlpha ((0.55f + 0.35f * rewireEnergy) * alpha));
        g.fillEllipse (point.x - 1.45f, point.y - 1.45f, 2.9f, 2.9f);
    }
}

void RackPatchBay::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    g.fillAll (colours::panel);

    g.setColour (colours::line);
    g.drawLine (bounds.getRight() - 0.5f, 0.0f,
                bounds.getRight() - 0.5f, bounds.getBottom(), 1.0f);

    if (stageCount <= 0 || bounds.getWidth() < 88.0f || bounds.getHeight() < 80.0f)
        return;

    const auto cableGain = 0.24f + 0.76f * smoothedRackAmount;
    for (int i = 0; i < cableCount; ++i)
    {
        const auto& cable = cables[(size_t) i];
        const auto jacketAlpha = juce::jlimit (0.0f, 1.0f,
                                               (isLight() ? 0.72f : 0.92f) * cableGain
                                               + 0.06f * rewireEnergy);
        const auto roundStroke = [] (float width)
        {
            return juce::PathStrokeType (width, juce::PathStrokeType::curved,
                                         juce::PathStrokeType::rounded);
        };

        // Flat cable: a single dark separator under one solid primary stroke.
        g.setColour (colours::dark.withAlpha (isLight() ? 0.24f : 0.72f));
        g.strokePath (cable.path, roundStroke (7.2f));
        g.setColour (cable.colour.withAlpha (0.90f * jacketAlpha));
        g.strokePath (cable.path, roundStroke (4.8f));
    }

    // Keep the direction of travel readable even at quiet levels. Signal and
    // rack mix still lift the intensity, but no longer make packets disappear.
    const auto packetAlpha = (0.50f + 0.50f * smoothedLevel)
                           * (0.62f + 0.38f * smoothedRackAmount);
    for (int i = 0; i < cableCount; ++i)
    {
        const auto& cable = cables[(size_t) i];

        for (int packet = 0; packet < 3; ++packet)
        {
            const auto progress = std::fmod (animationPhase + 0.083f * (float) i
                                              + (float) packet / 3.0f, 1.0f);
            const auto tailProgress = juce::jmax (0.0f, progress - 0.095f);
            const auto tail = pointOnCable (cable, tailProgress);
            const auto head = pointOnCable (cable, progress);
            const auto packetColour = cable.colour.interpolatedWith (colours::cueWhite, 0.52f);

            g.setColour (packetColour.withAlpha (0.25f * packetAlpha));
            g.fillEllipse (head.x - 7.0f, head.y - 7.0f, 14.0f, 14.0f);
            g.setColour (packetColour.withAlpha (0.96f * packetAlpha));
            g.drawLine ({ tail, head }, 2.35f);
            g.fillEllipse (head.x - 2.15f, head.y - 2.15f, 4.3f, 4.3f);
            g.setColour (juce::Colours::white.withAlpha (0.72f * packetAlpha));
            g.fillEllipse (head.x - 0.85f, head.y - 0.85f, 1.7f, 1.7f);
        }
    }

    const auto drawEndpoint = [this, &g] (const juce::String& label,
                                          juce::Point<float> jack,
                                          juce::Colour colour)
    {
        const juce::Rectangle<float> plate (4.0f, jack.y - 12.0f, 42.0f, 24.0f);
        g.setColour (colours::panel.withAlpha (0.96f));
        g.fillRoundedRectangle (plate, 4.0f);
        g.setColour (colour.withAlpha (0.82f));
        g.drawRoundedRectangle (plate, 4.0f, 1.0f);
        g.setFont (monoFont (8.0f, true));
        g.setColour (themedTitleColour (colour));
        g.drawText (label, plate.toNearestInt().withTrimmedLeft (16),
                    juce::Justification::centredLeft, false);
        drawJack (g, jack, colour, 1.0f, true);
    };

    drawEndpoint ("IN", inputJack, colours::cueBlue);
    drawEndpoint ("OUT", outputJack, colours::cueWhite);

    for (int i = 0; i < stageCount; ++i)
    {
        const auto& stage = stages[(size_t) i];
        const auto& geometry = stageGeometry[(size_t) i];
        if (! geometry.visible)
            continue;

        const auto powered = isStagePowered (i);
        const auto alpha = powered ? 1.0f : 0.58f;

        g.setColour (colours::panel.withAlpha (0.94f * alpha));
        g.fillRoundedRectangle (geometry.plate, 4.0f);
        g.setColour (stage.accent.withAlpha (0.78f * alpha));
        g.drawRoundedRectangle (geometry.plate, 4.0f, 1.0f);

        // The trace enters from the vertical rail and terminates directly at
        // the matching module's jack on the right edge.
        juce::Path trace;
        trace.startNewSubPath (geometry.inputJack);
        trace.lineTo (geometry.inputJack.x + 10.0f, geometry.inputJack.y + 10.0f);
        trace.lineTo (geometry.outputJack.x - 10.0f, geometry.outputJack.y + 10.0f);
        trace.lineTo (geometry.outputJack);
        g.setColour (stage.accent.withAlpha (0.56f * alpha));
        g.strokePath (trace, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));

        const auto badge = juce::Rectangle<float> (geometry.plate.getX() + 3.0f,
                                                   geometry.plate.getY() + 3.0f, 12.0f, 12.0f);
        g.setColour (stage.accent.withAlpha (powered ? 0.90f : 0.46f));
        g.fillEllipse (badge);
        g.setColour (colours::dark.withAlpha (powered ? 0.96f : 0.64f));
        g.setFont (monoFont (6.5f, true));
        g.drawText (orderLabels[(size_t) i], badge.toNearestInt(),
                    juce::Justification::centred, false);

        auto labelBounds = geometry.plate.toNearestInt().withTrimmedBottom (19);
        labelBounds.removeFromLeft (17);
        labelBounds.removeFromRight (2);
        g.setColour (themedTitleColour (stage.accent).withAlpha (0.92f * alpha));
        g.setFont (monoFont (8.0f, true));
        g.drawFittedText (stage.id, labelBounds, juce::Justification::centred, 1);

        if (geometry.monitorTap)
        {
            g.setColour (colours::creamDim.withAlpha (0.72f));
            g.setFont (monoFont (5.8f, true));
            g.drawText ("MONITOR TAP", geometry.plate.toNearestInt().withTrimmedTop (22),
                        juce::Justification::centred, false);
        }
        else if (! powered)
        {
            g.setColour (colours::creamDim.withAlpha (0.72f));
            g.setFont (monoFont (5.8f, true));
            g.drawText ("BYP", geometry.plate.toNearestInt().withTrimmedTop (22),
                        juce::Justification::centred, false);
        }

        drawJack (g, geometry.inputJack, stage.accent, alpha, true);
        drawJack (g, geometry.outputJack, stage.accent, alpha, true);
    }

    // Fixed legend masks scrolled cable geometry at the top of the rail.
    g.setColour (colours::panelHi);
    g.fillRect (0, 0, getWidth(), 31);
    g.setColour (colours::cueBlue);
    g.fillRect (0, 0, getWidth(), 2);
    g.setColour (colours::line);
    g.drawHorizontalLine (30, 0.0f, (float) getWidth());
    g.setFont (monoFont (9.0f, true));
    g.setColour (colours::cream.withAlpha (0.88f));
    g.drawText ("PATCH", 8, 4, getWidth() - 16, 13,
                juce::Justification::centredLeft, false);
    g.setFont (monoFont (7.0f, true));
    g.setColour (colours::creamDim.withAlpha (0.78f));
    g.drawText ("TOP  >  BOTTOM", 8, 17, getWidth() - 16, 11,
                juce::Justification::centredLeft, false);
}

} // namespace cue
