#include "silverland/dsp/Presets.h"

#include <array>

namespace silverland {

namespace {

using enum Parameter;
using Setting = FactoryPreset::Setting;

constexpr float on = 1.0f;
constexpr float twoHeads = 1.0f;
constexpr float pingPong = 2.0f;
constexpr float room = 0.0f;
constexpr float plate = 1.0f;
constexpr float hall = 2.0f;
constexpr float shimmer = 3.0f;

// Clean.
constexpr Setting silverlandClean[]{{output, 3}, {gain, 3.5f},      {treble, 5.5f}, {bass, 5},
                                    {deep, on},  {reverbReturn, 3}, {master, 8}};
constexpr Setting crystal[]{{output, -1.5f},    {gain, 3},     {treble, 5.5f},
                            {middle, 4.5f},     {bass, 5},     {bright, on},
                            {reverbReturn, 2},  {spaceOn, on}, {spaceMode, plate},
                            {spaceDecay, 1.8f}, {spaceMix, 2}};
constexpr Setting velvet[]{
    {output, 5.5f}, {gain, 4},       {treble, 3.5f},    {middle, 6.5f},
    {bass, 5.5f},   {contour, 3.5f}, {reverbReturn, 3}, {microphonePosition, 7}};
constexpr Setting rain[]{{output, 1.5f},  {gain, 3.5f},         {treble, 5.5f},
                         {deep, on},      {echoOn, on},         {echoMode, twoHeads},
                         {echoTime, 480}, {echoFeedback, 3.5f}, {echoWidth, 8},
                         {echoMix, 2.5f}, {spaceOn, on},        {spaceMode, hall},
                         {spaceDecay, 4}, {spacePreDelay, 40},  {spaceMix, 2.5f}};
// Crunch.
constexpr Setting edge[]{{output, -2}, {gain, 5.5f}, {middle, 5.5f}, {reverbReturn, 2.5f}};
constexpr Setting sundayBlues[]{{output, -5.5f}, {gain, 6.5f},        {treble, 5},
                                {middle, 6.5f},  {bass, 4.5f},        {mid, on},
                                {contour, 4.5f}, {reverbReturn, 3.5f}};
constexpr Setting bite[]{{output, -8}, {gain, 4.5f}, {treble, 5.5f}, {middle, 6.5f},
                         {bass, 4},    {dirty, on},  {master, 6},    {contour, 5.5f}};
constexpr Setting everythingTen[]{
    {output, -7},     {gain, 9},       {treble, 4.5f}, {middle, 6.5f},
    {bass, 4.5f},     {contour, 3.5f}, {master, 10},   {microphonePosition, 6.5f},
    {reverbReturn, 2}};
// Lead.
constexpr Setting singing[]{{output, -8.5f},   {gain, 6.5f},   {treble, 4.5f}, {middle, 7},
                            {bass, 4},         {mid, on},      {dirty, on},    {master, 5.5f},
                            {reverbReturn, 4}, {contour, 4.5f}};
constexpr Setting silverThread[]{
    {output, -9.5f}, {gain, 7},      {treble, 5},   {middle, 6.5f},     {bass, 3.5f},
    {dirty, on},     {master, 5.5f}, {echoOn, on},  {echoTime, 420},    {echoFeedback, 3.5f},
    {echoMix, 2},    {echoWidth, 6}, {spaceOn, on}, {spaceMode, plate}, {spaceDecay, 2.2f},
    {spaceMix, 1.8f}};
// Ambience.
constexpr Setting octaves[]{{output, 0},     {gain, 3.5f},        {treble, 5},
                            {deep, on},      {spaceOn, on},       {spaceMode, shimmer},
                            {spaceDecay, 7}, {spacePreDelay, 30}, {spaceHighCut, 7000},
                            {spaceMix, 4.5f}};
constexpr Setting cathedral[]{
    {output, 2.5f},    {gain, 3},          {treble, 5.5f},      {deep, on},         {spaceOn, on},
    {spaceMode, hall}, {spaceDecay, 6.5f}, {spacePreDelay, 60}, {spaceLowCut, 220}, {spaceMix, 4}};
constexpr Setting slapback[]{
    {output, -6},   {gain, 5},         {treble, 6},        {middle, 5},
    {bright, on},   {echoOn, on},      {echoTime, 115},    {echoFeedback, 1.2f},
    {echoDrive, 5}, {echoTreble, 4},   {echoWidth, 2},     {echoMix, 3},
    {spaceOn, on},  {spaceMode, room}, {spaceDecay, 0.8f}, {spaceMix, 2}};
constexpr Setting night[]{{output, 1.5f},      {gain, 4},
                          {treble, 4.5f},      {deep, on},
                          {echoOn, on},        {echoMode, pingPong},
                          {echoTime, 520},     {echoFeedback, 5.5f},
                          {echoModulation, 5}, {echoTreble, 3.5f},
                          {echoWidth, 10},     {echoMix, 3.5f},
                          {spaceOn, on},       {spaceMode, hall},
                          {spaceDecay, 5},     {spaceMix, 2.5f}};

constexpr std::array<FactoryPreset, 14> presets{{
    {"Clean", "Silverland", silverlandClean},
    {"Clean", "Cristal", crystal},
    {"Clean", "Velours", velvet},
    {"Clean", "Arpèges sous la pluie", rain},
    {"Crunch", "Au bord du grain", edge},
    {"Crunch", "Blues du dimanche", sundayBlues},
    {"Crunch", "Rythmique qui mord", bite},
    {"Crunch", "Tout à fond", everythingTen},
    {"Lead", "Solo chantant", singing},
    {"Lead", "Fil d'argent", silverThread},
    {"Ambiance", "Nuage d'octaves", octaves},
    {"Ambiance", "Cathédrale", cathedral},
    {"Ambiance", "Slapback", slapback},
    {"Ambiance", "Ping-pong nocturne", night},
}};

} // namespace

Panel FactoryPreset::panel() const {
    Panel panel;
    for (const Setting& setting : settings)
        panel[setting.parameter] = setting.value;
    return panel;
}

std::span<const FactoryPreset> factoryPresets() noexcept {
    return presets;
}

} // namespace silverland
