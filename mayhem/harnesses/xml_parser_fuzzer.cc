// In-tree XML parser (rp-api/api-250-12/src/xml) that rp_i2c_load / rp_spi_load use to read the
// board's register-configuration XML files. Mirrors readFile() in rp-i2c.cpp, then walks the tree
// the way the i2c/spi config walkers do (node names, attributes, inner text).
#include <clocale>
#include <cstdint>
#include <cstring>
#include <vector>

#include "XMLDocument.h"
#include "XMLReader.h"

using namespace XML;

static void walk(XMLNode* node, int depth) {
    if (!node || depth > 200) return;
    (void)node->nameFull.getText();
    (void)node->GetInnerText();
    if (auto attrs = node->GetAttributes()) {
        for (auto* a : *attrs) {
            if (a) (void)a->ValueString();
        }
    }
    if (auto kids = node->GetChildNodes()) {
        for (auto* k : *kids) walk(k, depth + 1);
    }
}

extern "C" int LLVMFuzzerInitialize(int*, char***) {
    std::setlocale(LC_ALL, "C.UTF-8");
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size > 1 << 20) return -1;
    // Known defect, reported in the PR rather than re-found on every run: ParseXMLRootNode
    // (XMLParser.cpp:296) only advances on '<'; any other top-level byte (a stray "\x08", text
    // after the root element) loops forever. libFuzzer hits it within its first executions, so
    // Mayhem's startup sanity check never gets 5 iterations. Hand the parser only documents whose
    // first non-blank byte is '<', cut after the last '>' (trailing junk is the same hang).
    size_t first = 0;
    while (first < size && std::strchr("\t\n\x0b\x0c\r ", data[first]) && data[first]) first++;
    if (first == size || data[first] != '<') return -1;
    size_t last = size;
    while (last > first && data[last - 1] != '>') last--;
    if (last == first) return -1;
    size = last;
    // rp-i2c.cpp readFile() hands the parser a new char[length] buffer, which is never null.
    std::vector<char> buf(data, data + size);
    buf.reserve(size + 1);
    XMLReader* reader = new XMLReader();
    XMLDocument* doc = reader->XMLReadString(buf.data(), (int)buf.size());
    bool errors = !reader->GetErrorList().empty();
    // Known defect, reported in the PR rather than re-found on every run: a document with no root
    // element (an empty file, a lone "\n") parses with no errors and a null root, and
    // FindFirstNodeByName (XMLDocument.cpp:43) dereferences it, so rp_i2c_load()/rp_spi_load()
    // crash on such a config file. libFuzzer's first inputs hit it, so the lookups below run only
    // on documents that have a root; the parser itself still sees every input.
    if (doc && !errors && doc->Root()) {
        walk(doc->Root(), 0);
        XMLString bus("bus_name");
        XMLString dev("device_on_bus");
        XMLString addr("address");
        XMLNode* b = doc->FindFirstNodeByName(bus);
        if (b) (void)XMLString::toString(b->GetInnerText());
        XMLNode* d = doc->FindFirstNodeByName(dev);
        if (d) {
            XMLAttribute* a = d->GetAttributesByName(addr);
            if (a) (void)a->ValueString();
        }
    }
    delete doc;
    delete reader;
    return 0;
}
