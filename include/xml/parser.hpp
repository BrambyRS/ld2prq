#pragma once

#include <string>
#include <vector>
#include <map>

namespace xml_parser {
/**
 * @brief Represents an XML element with a name, text content, attributes, and child elements.
 */
struct Element {
    std::string name;
    std::string text;
    std::map<std::string, std::string> attributes;
    std::vector<Element> children;
};

/**
 * @brief Parses an XML string and returns the root XML element.
 *
 * @param file_path The path to the XML file to parse.
 * @return The root XML element.
 */
Element parse(const std::string& file_path);

} // namespace xml_parser