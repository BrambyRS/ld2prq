#include <iostream>
#include <vector>
#include <string>

#include "xml/parser.hpp"
#include "LDXParser.hpp"

xml_parser::Element get_field(const xml_parser::Element& parent, const std::string& name) {
    for (const xml_parser::Element& child : parent.children) {
        if (child.name == name) {
            return child;
        }
    }

    throw std::runtime_error("Field not found: " + name);
}

xml_parser::Element get_nested_field(const xml_parser::Element& parent, const std::string& name) {
    // Strip field names at each point
    std::vector<std::string> field_names;
    size_t last = 0;
    for (size_t i = 0; i < name.size(); i++) {
        if (name[i] == '.') {
            field_names.push_back(name.substr(last, i - last));
            last = i + 1;
        }
    }
    field_names.push_back(name.substr(last));

    xml_parser::Element result;
    xml_parser::Element current = parent;
    for (const std::string& field_name : field_names) {
        try {
            current = get_field(current, field_name);
            result = current;
        } catch (const std::exception& e) {
            throw std::runtime_error(std::string("Error getting nested field '") + field_name +
                                     "': " + e.what());
        }
    }
    return result;
}

LDXContent parse_ldx(const std::string& file_name) {
    xml_parser::Element root;
    try {
        root = xml_parser::parse(file_name);
    } catch (const std::exception& e) {
        throw std::runtime_error(std::string("Error parsing LDX file: ") + e.what());
    }

    if (root.name != "LDXFile") {
        throw std::runtime_error("Expected LDXFile as root element");
    }

    // Find Layers.Layer.MarkerBlock.MarkerGroup
    xml_parser::Element marker_group =
        get_nested_field(root, "Layers.Layer.MarkerBlock.MarkerGroup");

    unsigned int n_laps =
        marker_group.children.size() + 1; // Each marker indicates crossing the start/finish line

    std::cout << "Number of laps: " << n_laps << std::endl;

    std::vector<unsigned int> lap_times(n_laps - 1);
    unsigned int last_crossing_time = 0;

    // Each element of marker_group.children should be a `Marker` element with a `Time` attribute.
    // The `Time` attribute is the integer number of microseconds since the data logging start,
    // and the number may be in scientific notation.
    for (size_t i = 0; i < n_laps - 1; i++) {
        xml_parser::Element marker = marker_group.children[i];
        if (marker.name != "Marker") {
            throw std::runtime_error("Expected Marker element");
        }

        // Only check if `class` is "BCN"
        std::string class_attr;
        try {
            class_attr = marker.attributes["ClassName"];
        } catch (const std::exception& e) {
            throw std::runtime_error(std::string("Error getting class attribute: ") + e.what());
        }

        if (class_attr != "BCN") {
            continue;
        }

        std::string time_attr;
        try {
            time_attr = marker.attributes["Time"];
        } catch (const std::exception& e) {
            throw std::runtime_error(std::string("Error getting Time attribute: ") + e.what());
        }

        unsigned int this_crossing_time = std::stoul(time_attr);
        lap_times[i] = this_crossing_time - last_crossing_time;
        last_crossing_time = this_crossing_time;
    }

    return LDXContent{n_laps, lap_times};
}
