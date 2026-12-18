#include <cassert>
#include <initializer_list>
#include <string>
#include <string_view>
#include "audio/viseme.hpp"

int main()
{
    using voice_experiment::Viseme;
    constexpr std::string_view wide[] = {"AA","AE","AH","AW","AY"};
    constexpr std::string_view spread[] = {"EH","ER","EY","IH","IY","CH","DH","D","G","HH","JH","K","L","N","NG","R","S","SH","T","TH","Y","Z","ZH"};
    constexpr std::string_view rounded[] = {"AO","OW","OY","UH","UW","W"};
    for (auto phone : wide) assert(voice_experiment::viseme_for(phone) == Viseme::wide_open);
    for (auto phone : spread) assert(voice_experiment::viseme_for(phone) == Viseme::spread);
    for (auto phone : rounded) assert(voice_experiment::viseme_for(phone) == Viseme::rounded);
    constexpr std::string_view vowels[] = {"AA","AE","AH","AO","AW","AY","EH","ER","EY","IH","IY","OW","OY","UH","UW"};
    for (auto phone : vowels) {
        const auto expected = voice_experiment::viseme_for(phone);
        for (char stress = '0'; stress <= '2'; ++stress) {
            std::string stressed(phone);
            stressed.push_back(stress);
            assert(voice_experiment::viseme_for(stressed) == expected);
        }
    }
    for (auto phone : {"M","B","P"}) assert(voice_experiment::viseme_for(phone) == Viseme::closed);
    for (auto phone : {"F","V"}) assert(voice_experiment::viseme_for(phone) == Viseme::teeth);
    assert(voice_experiment::viseme_for("AH0") == Viseme::wide_open);
    assert(voice_experiment::viseme_for("IY2") == Viseme::spread);
    for (auto phone : {"SIL", "SP", "PAU", "BOGUS"}) assert(voice_experiment::viseme_for(phone) == Viseme::closed);
    voice_experiment::VisemeTimeline timeline;
    assert(timeline.append(0, Viseme::closed));
    assert(timeline.append(10, Viseme::teeth));
    assert(timeline.append(20, Viseme::teeth)); // merged
    assert(timeline.append(30, Viseme::rounded));
    assert(timeline.size == 3);
    assert(timeline.at(9) == Viseme::closed && timeline.at(10) == Viseme::teeth);
    assert(timeline.at(29) == Viseme::teeth && timeline.at(30) == Viseme::rounded);
}
