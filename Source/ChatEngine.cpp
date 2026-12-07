#include "ChatEngine.h"

namespace dl
{
namespace
{
struct Rule
{
    const char* keys;          // raices separadas por espacio
    float d[kMasterN];         // cambio por unidad: low, mid, high, comp, punch, sat, width, verb, delay, loud, out
    bool zeroable;
};

//                 low   mid   high  comp  punch sat   width verb  delay loud  out
const Rule kRules[] = {
    { "brillant brillo agudo bright treble air aire crisp clarid claro definicion presencia",   {  0,  0.5f,  3, 0, 0, 0, 0, 0, 0, 0, 0 }, false },
    { "oscur dark apagad mate muffled",                                                         {  0,  0,  -3.5f, 0, 0, 0, 0, 0, 0, 0, 0 }, false },
    { "grave bass bajos sub 808 profund peso boom lows pesad lowend",                           {  3,  0,   0, 0, 0, 0, 0, 0, 0, 0, 0 }, false },
    { "medios mids mid cuerpo body",                                                            {  0, 2.5f, 0, 0, 0, 0, 0, 0, 0, 0, 0 }, false },
    { "calid warm analog",                                                                      { 1.5f, 0, -1.5f, 0, 0, 0.1f, 0, 0, 0, 0, 0 }, false },
    { "fuerte volumen loud potencia potente power",                                             {  0,  0,   0, 0.05f, 0, 0, 0, 0, 0, 0.18f, 0 }, false },
    { "suave soft gentle dinamic natural",                                                      {  0,  0,   0, -0.15f, 0, -0.05f, 0, 0, 0, -0.1f, 0 }, false },
    { "punch pegada golpe ataque impacto snap transitor pega",                                  {  0,  0,   0, 0.04f, 0.2f, 0, 0, 0, 0, 0, 0 }, false },
    { "comprim compres glue pegamento densidad dense",                                          {  0,  0,   0, 0.2f, 0, 0, 0, 0, 0, 0, 0 }, false },
    { "saturac distors sucio grit drive crunch cinta tape sature",                              {  0,  0,   0, 0, 0, 0.2f, 0, 0, 0, 0, 0 }, true },
    { "ancho ancha amplio wide stereo espacioso",                                               {  0,  0,   0, 0, 0, 0, 0.25f, 0, 0, 0, 0 }, false },
    { "mono estrecho narrow centrad angosto",                                                   {  0,  0,   0, 0, 0, 0, -0.3f, 0, 0, 0, 0 }, false },
    { "reverb sala room hall ambiente atmosfer",                                                {  0,  0,   0, 0, 0, 0, 0, 0.2f, 0, 0, 0 }, true },
    { "eco delay echo repeticion",                                                              {  0,  0,   0, 0, 0, 0, 0, 0, 0.2f, 0, 0 }, true },
    { "limpio clean transparente cristalino",                                                   {  0,  0,   0, -0.05f, 0, -0.2f, 0, 0, 0, 0, 0 }, false },
    { "seco dry",                                                                               {  0,  0,   0, 0, 0, 0, 0, -0.3f, -0.15f, 0, 0 }, false },
    { "trap",                                                                                   {  3,  0,   1, 0, 0, 0.15f, 0, 0, 0, 0.1f, 0 }, false },
    { "lofi",                                                                                   {  1,  0,  -4, 0, 0, 0.3f, -0.2f, 0.15f, 0.1f, 0, 0 }, false },
    { "radio comercial pop mainstream",                                                         {  1,  0,   2, 0.25f, 0, 0, 0, 0, 0, 0.25f, 0 }, false },
    { "vintage retro oldschool boombap clasico",                                                {  2,  0,  -2, 0, 0, 0.25f, 0, 0, 0, 0, 0 }, false },
    { "cine cinemat epic epico",                                                                {  2,  0,   0, 0, 0, 0, 0.3f, 0.35f, 0, 0, 0 }, false },
    { "club edm electron dance",                                                                { 2.5f, 0,  2, 0.3f, 0, 0, 0, 0, 0, 0.3f, 0 }, false },
    { "intimo acustic folk organic organico",                                                   {  0,  0,   0, -0.1f, 0, -0.1f, 0, 0.15f, 0, -0.1f, 0 }, false },
    { "agresiv duro aggressive hard",                                                           {  0,  0,   0, 0, 0.2f, 0.25f, 0, 0, 0, 0.2f, 0 }, false }
};

const char* const kNeg[]    { "menos", "less", "reduce", "reduc", "baja", "bajar", "quita", "quitar", "sin", "remove", "no", "without", "lower", "disminuye", "elimina", "elimin" };
const char* const kHardNeg[] { "sin", "quita", "quitar", "elimina", "elimin", "remove", "without" };
const char* const kStrong[] { "mucho", "muy", "bastante", "super", "much", "very", "really", "extra", "demasiado", "bien" };
const char* const kWeak[]   { "poco", "poquito", "ligeramente", "slightly", "bit", "little", "subtle", "leve" };
const char* const kReset[]  { "reset", "restablece", "reinicia", "reiniciar", "original", "automatico", "auto", "empezar", "cero" };
const char* const kHelp[]   { "ayuda", "help", "ejemplos", "comandos" };
const char* const kEsWords[] { "mas", "menos", "quiero", "pon", "sube", "baja", "muy", "poco", "graves", "brillante", "suena", "dame", "hazlo",
                         "que", "el", "la", "los", "un", "por", "favor", "mucho", "sin", "con", "agudos", "medios", "fuerte", "suave",
                         "limpio", "ancho", "espacio", "oscuro", "calido", "mas", "quita", "ponle" };

template <size_t N>
bool inList (const juce::String& t, const char* const (&list)[N])
{
    for (auto w : list) if (t == w) return true;
    return false;
}

bool stemMatch (const juce::String& tok, const juce::String& stem)
{
    if (stem.length() <= 3) return tok == stem;
    return tok.startsWith (stem);
}

juce::String normalise (juce::String s)
{
    s = s.toLowerCase();
    static const char* from[] { "\xc3\xa1", "\xc3\xa9", "\xc3\xad", "\xc3\xb3", "\xc3\xba", "\xc3\xb1", "\xc3\xbc" };
    static const char* to[]   { "a", "e", "i", "o", "u", "n", "u" };
    for (int i = 0; i < 7; ++i) s = s.replace (juce::CharPointer_UTF8 (from[i]), to[i]);
    s = s.replace ("lo-fi", "lofi").replace ("lo fi", "lofi").replace ("boom bap", "boombap").replace ("boom-bap", "boombap")
         .replace ("low end", "lowend");
    juce::String out;
    for (auto c : s) out << (juce::CharacterFunctions::isLetterOrDigit (c) ? juce::String::charToString (c) : juce::String (" "));
    return out;
}

juce::String fmtChange (int i, float d, bool es)
{
    static const char* en[kMasterN] { "low end", "mids", "highs", "compression", "punch", "saturation", "stereo width", "reverb", "delay", "loudness", "output" };
    static const char* sp[kMasterN] { "graves", "medios", "agudos", "compresi\xc3\xb3n", "punch", "saturaci\xc3\xb3n", "ancho est\xc3\xa9reo", "reverb", "delay", "volumen", "salida" };
    const juce::String name = es ? juce::String (juce::CharPointer_UTF8 (sp[i])) : juce::String (en[i]);
    const bool db = (i <= mHigh || i == mOut);
    const float v = db ? d : d * 100.f;
    return name + " " + (v >= 0.f ? "+" : "") + juce::String (v, db ? 1 : 0) + (db ? " dB" : "%");
}
} // namespace

ChatResult chatInterpret (const juce::String& text, const MasterSettings& current, bool defaultEs)
{
    ChatResult res;
    res.target = current;

    const auto norm = normalise (text);
    juce::StringArray tok;
    tok.addTokens (norm, " ", "");
    tok.removeEmptyStrings();

    int esHits = 0;
    for (auto& t : tok) if (inList (t, kEsWords)) ++esHits;
    static const char* const kEnWords[] { "more", "less", "brighter", "darker", "louder", "softer", "wider", "narrower", "make", "it",
                                          "the", "please", "want", "bass", "warm", "tighter", "punchier", "help", "add", "remove",
                                          "can", "you", "sound", "sounds", "back" };
    int enHits = 0;
    for (auto& t : tok) if (inList (t, kEnWords)) ++enHits;
    const bool es = esHits > 0 ? true : (enHits > 0 ? false : defaultEs);   // si no hay pistas, usa el idioma del perfil

    float delta[kMasterN] {};
    bool any = false;

    for (auto& t : tok)
    {
        if (inList (t, kReset)) res.wantsReset = true;
        if (inList (t, kHelp))
        {
            res.reply = es ? juce::String (juce::CharPointer_UTF8 ("Puedes decirme cosas como: \xc2\xab" "m\xc3\xa1s brillante\xc2\xbb, \xc2\xab" "m\xc3\xa1s punch\xc2\xbb, \xc2\xab" "m\xc3\xa1s graves\xc2\xbb, \xc2\xab" "suena a lofi\xc2\xbb, \xc2\xab" "m\xc3\xa1s ancho\xc2\xbb, \xc2\xab" "menos reverb\xc2\xbb, \xc2\xab" "m\xc3\xa1s fuerte\xc2\xbb, \xc2\xab" "estilo radio\xc2\xbb o \xc2\xab" "vuelve al autom\xc3\xa1tico\xc2\xbb."))
                           : "Try things like: \"brighter\", \"more punch\", \"more bass\", \"make it lofi\", \"wider\", \"less reverb\", \"louder\", \"radio style\" or \"back to auto\".";
            res.understood = true;
            return res;
        }
    }

    for (int i = 0; i < tok.size(); ++i)
    {
        for (const auto& r : kRules)
        {
            juce::StringArray stems;
            stems.addTokens (r.keys, " ", "");
            bool hit = false;
            for (auto& st : stems) if (stemMatch (tok[i], st)) { hit = true; break; }
            if (! hit) continue;

            bool neg = false, hard = false, strong = false, weak = false;
            for (int k = juce::jmax (0, i - 3); k < i; ++k)
            {
                if (inList (tok[k], kNeg))    neg = true;
                if (inList (tok[k], kHardNeg)) hard = true;
                if (inList (tok[k], kStrong)) strong = true;
                if (inList (tok[k], kWeak))   weak = true;
            }
            float mult = neg ? -1.f : 1.f;
            if (neg && hard && r.zeroable) mult = -3.f;
            if (strong) mult *= 1.8f;
            if (weak)   mult *= 0.5f;
            for (int p = 0; p < kMasterN; ++p) delta[p] += r.d[p] * mult;
            any = true;
        }
    }

    juce::StringArray changes;
    for (int p = 0; p < kMasterN; ++p)
    {
        float lo, hi;
        masterRange (p, lo, hi);
        const float nv = juce::jlimit (lo, hi, current.v[p] + delta[p]);
        const float d = nv - current.v[p];
        res.target.v[p] = nv;
        if (std::abs (d) > 0.004f) changes.add (fmtChange (p, d, es));
    }

    if (res.wantsReset)
    {
        res.understood = true;
        res.reply = es ? juce::String (juce::CharPointer_UTF8 ("Vuelvo al master autom\xc3\xa1tico para este g\xc3\xa9nero y analizo tu patr\xc3\xb3n de nuevo."))
                       : "Going back to the automatic master for this genre and re-analysing your pattern.";
        return res;
    }
    if (! any || changes.isEmpty())
    {
        res.understood = false;
        res.reply = es ? juce::String (juce::CharPointer_UTF8 ("No estoy seguro de haber entendido. Prueba con: \xc2\xab" "m\xc3\xa1s brillante\xc2\xbb, \xc2\xab" "m\xc3\xa1s punch\xc2\xbb, \xc2\xab" "m\xc3\xa1s graves\xc2\xbb, \xc2\xab" "suena a lofi\xc2\xbb, \xc2\xab" "m\xc3\xa1s ancho\xc2\xbb o escribe \xc2\xab" "ayuda\xc2\xbb."))
                       : "I'm not sure I got that. Try: \"brighter\", \"more punch\", \"more bass\", \"make it lofi\", \"wider\" or type \"help\".";
        return res;
    }
    res.understood = true;
    const auto list = changes.joinIntoString (", ");
    res.reply = es ? juce::String (juce::CharPointer_UTF8 ("Listo, ajust\xc3\xa9: ")) + list + juce::String (juce::CharPointer_UTF8 (". Esc\xc3\xba" "chalo y dime si lo quieres distinto."))
                   : "Done, I adjusted: " + list + ". Have a listen and tell me if you want it different.";
    return res;
}
} // namespace dl
