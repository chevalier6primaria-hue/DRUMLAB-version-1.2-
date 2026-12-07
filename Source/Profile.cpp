#include "Profile.h"

juce::File Profile::file()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("TapeLab").getChildFile ("DRUMLAB").getChildFile ("profile.xml");
}

void Profile::load()
{
    // idioma por defecto: el del sistema
    lang = juce::SystemStats::getUserLanguage().startsWithIgnoreCase ("es") ? 1 : 0;

    const auto f = file();
    if (! f.existsAsFile()) return;
    if (auto xml = juce::XmlDocument::parse (f))
    {
        if (xml->hasTagName ("DRUMLAB_PROFILE"))
        {
            done  = xml->getBoolAttribute ("done", false);
            name  = xml->getStringAttribute ("name");
            genre = juce::jlimit (0, 9, xml->getIntAttribute ("genre", 0));
            lang  = juce::jlimit (0, 1, xml->getIntAttribute ("lang", lang));
            scale = juce::jlimit (0.5f, 2.f, (float) xml->getDoubleAttribute ("scale", 1.0));
            extraFolders.clear();
            for (auto* e : xml->getChildWithTagNameIterator ("Folder")) extraFolders.add (e->getAllSubText());
        }
    }
}

void Profile::save() const
{
    juce::XmlElement xml ("DRUMLAB_PROFILE");
    xml.setAttribute ("done", done);
    xml.setAttribute ("name", name);
    xml.setAttribute ("genre", genre);
    xml.setAttribute ("lang", lang);
    xml.setAttribute ("scale", (double) scale);
    for (auto& fo : extraFolders) xml.createNewChildElement ("Folder")->addTextElement (fo);
    const auto f = file();
    f.getParentDirectory().createDirectory();
    xml.writeTo (f);
}
