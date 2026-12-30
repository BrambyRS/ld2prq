#include <cctype>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include "xml/parser.hpp"
#include "LDXParser.hpp"

/**
 * @brief Parses a timestamp string into integer microseconds, using integer
 *        arithmetic only (no floating point).
 *
 * Accepts plain integers ("402218646") and scientific notation
 * ("4.02218646000000000e+08", "4e+08", "4E+08"). The value is computed by
 * shifting the decimal point in the digit string: a positive net shift
 * appends zeros (multiply by 10^shift), a negative net shift drops digits
 * from the right (divide by 10^-shift). Conversion to an integer happens
 * once, at the end.
 *
 * Dropped digits are inspected rather than silently discarded:
 *  - all zeros  -> the division was exact
 *  - otherwise  -> round-half-up on the first dropped digit (a fractional
 *                  microsecond rounds to the nearest whole microsecond;
 *                  replace with a throw if strict rejection is preferred)
 *
 * @param time_str The raw Time attribute string.
 * @return The timestamp in microseconds.
 * @throws std::runtime_error on malformed input: empty string, invalid
 *         characters, multiple dots/exponents, signed mantissa, missing
 *         digits, or a value that overflows uint64_t.
 */
uint64_t parse_time(const std::string& time_str) {
    if (time_str.empty()) {
        throw std::runtime_error("parse_time: empty time string");
    }

    // ── Split into mantissa and exponent ──────────────────────────────────
    const size_t e_pos = time_str.find_first_of("eE");
    if (e_pos != std::string::npos &&
        time_str.find_first_of("eE", e_pos + 1) != std::string::npos) {
        throw std::runtime_error("parse_time: multiple exponents in '" + time_str + "'");
    }

    const std::string mantissa =
        (e_pos == std::string::npos) ? time_str : time_str.substr(0, e_pos);

    int exponent = 0;
    if (e_pos != std::string::npos) {
        const std::string exp_str = time_str.substr(e_pos + 1);
        size_t i = 0;
        if (i < exp_str.size() && (exp_str[i] == '+' || exp_str[i] == '-')) {
            i++;
        }
        if (i == exp_str.size()) {
            throw std::runtime_error("parse_time: missing exponent digits in '" + time_str + "'");
        }
        for (; i < exp_str.size(); i++) {
            if (!std::isdigit(static_cast<unsigned char>(exp_str[i]))) {
                throw std::runtime_error("parse_time: invalid exponent in '" + time_str + "'");
            }
        }
        try {
            exponent = std::stoi(exp_str);
        } catch (const std::exception&) {
            throw std::runtime_error("parse_time: exponent out of range in '" + time_str + "'");
        }
    }

    // ── Validate mantissa and split into integer/fraction digits ──────────
    if (mantissa.empty()) {
        throw std::runtime_error("parse_time: missing mantissa in '" + time_str + "'");
    }
    if (mantissa[0] == '-' || mantissa[0] == '+') {
        throw std::runtime_error("parse_time: signed mantissa in '" + time_str + "'");
    }

    const size_t dot = mantissa.find('.');
    if (dot != std::string::npos && mantissa.find('.', dot + 1) != std::string::npos) {
        throw std::runtime_error("parse_time: multiple decimal points in '" + time_str + "'");
    }

    const std::string int_part = mantissa.substr(0, dot); // dot==npos -> whole mantissa
    const std::string frac_part = (dot == std::string::npos) ? "" : mantissa.substr(dot + 1);

    for (const char c : int_part) {
        if (!std::isdigit(static_cast<unsigned char>(c))) {
            throw std::runtime_error("parse_time: invalid character in '" + time_str + "'");
        }
    }
    for (const char c : frac_part) {
        if (!std::isdigit(static_cast<unsigned char>(c))) {
            throw std::runtime_error("parse_time: invalid character in '" + time_str + "'");
        }
    }
    if (int_part.empty() && frac_part.empty()) {
        throw std::runtime_error("parse_time: no digits in '" + time_str + "'");
    }

    // ── Apply the decimal shift on the digit string ───────────────────────
    // value = digits * 10^(exponent - frac_digit_count)
    std::string digits = int_part + frac_part;
    const long long shift =
        static_cast<long long>(exponent) - static_cast<long long>(frac_part.size());

    bool round_up = false;
    if (shift >= 0) {
        // Multiply: append zeros. uint64_t max has 20 digits, so anything
        // longer is guaranteed to overflow — reject before allocating.
        if (digits.size() + static_cast<size_t>(shift) > 20) {
            throw std::runtime_error("parse_time: value out of range in '" + time_str + "'");
        }
        digits.append(static_cast<size_t>(shift), '0');
    } else {
        // Divide: drop k digits from the right.
        const size_t k = static_cast<size_t>(-shift);
        if (k > digits.size()) {
            digits = "0"; // value < 0.1 -> rounds to 0
        } else if (k == digits.size()) {
            round_up = digits[0] >= '5'; // 0.xxx -> 0 or 1
            digits = "0";
        } else {
            const std::string dropped = digits.substr(digits.size() - k);
            digits = digits.substr(0, digits.size() - k);
            round_up = dropped[0] >= '5'; // round-half-up on first dropped digit
        }
    }

    // ── Convert once, at the end ──────────────────────────────────────────
    uint64_t value;
    try {
        value = std::stoull(digits); // throws out_of_range if > uint64 max
    } catch (const std::exception&) {
        throw std::runtime_error("parse_time: value out of range in '" + time_str + "'");
    }
    if (round_up) {
        if (value == UINT64_MAX) {
            throw std::runtime_error("parse_time: value out of range in '" + time_str + "'");
        }
        value += 1;
    }
    return value;
}

/**
 * @brief Finds a direct child element by name.
 *
 * Searches the immediate children of @p parent for the first element whose
 * name matches @p name. Only direct children are considered; nested lookups
 * are handled by get_nested_field().
 *
 * @param parent The element whose children are searched.
 * @param name   The name of the child element to find.
 * @return A copy of the matching child element.
 * @throws std::runtime_error if no child with the given name exists.
 */
xml_parser::Element get_field(const xml_parser::Element& parent, const std::string& name) {
    for (const xml_parser::Element& child : parent.children) {
        if (child.name == name) {
            return child;
        }
    }

    throw std::runtime_error("Field not found: " + name);
}

/**
 * @brief Finds a nested element by following a dot-separated path.
 *
 * Splits @p name on '.' and walks the element tree one level per component,
 * starting from @p parent. For example, "Layers.Layer.MarkerBlock.MarkerGroup"
 * selects the MarkerGroup inside the first MarkerBlock inside the first Layer
 * inside the first Layers element. At each level only the first matching
 * child is followed; later siblings with the same name are ignored.
 *
 * @param parent The element to start the search from.
 * @param name   Dot-separated path of element names to follow.
 * @return A copy of the element at the end of the path.
 * @throws std::runtime_error if any component of the path is not found; the
 *         message names the failing component.
 */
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

    const uint64_t n_laps =
        marker_group.children.size() + 1; // Each marker indicates crossing the start/finish line

    std::cout << "Number of laps: " << n_laps << std::endl;

    std::vector<uint64_t> lap_times(n_laps - 1);
    uint64_t last_crossing_time = 0;

    // Each element of marker_group.children should be a `Marker` element with a `Time`
    // attribute. The `Time` attribute is the integer number of microseconds since the data
    // logging start, and the number may be in scientific notation.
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

        const uint64_t this_crossing_time = parse_time(time_attr);
        if (this_crossing_time < last_crossing_time) {
            throw std::runtime_error("parse_ldx: marker times are not monotonically increasing");
        }
        lap_times[i] = this_crossing_time - last_crossing_time;
        last_crossing_time = this_crossing_time;
    }

    return LDXContent{n_laps, lap_times};
}
