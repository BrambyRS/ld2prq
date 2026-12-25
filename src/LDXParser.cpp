#include <iostream>

#include "LDXParser.hpp"

/**
 * @brief Parses an XML declaration from the tokenizer
 */
LDXParser::TokenTypes::XMLDeclaration parse_xml_declaration(LDXParser::Tokenizer& tokenizer) {
    // TODO: Implement XML declaration parsing
}

/**
 * @brief Parses a generic tag from the tokenizer
 */
LDXParser::Token parse_generic_tag(LDXParser::Tokenizer& tokenizer) {
    // TODO: Implement generic tag parsing
}

/**
 * @brief Parses text content from the tokenizer
 */
LDXParser::TokenTypes::Text parse_text_content(LDXParser::Tokenizer& tokenizer) {
    // TODO: Implement text content parsing
}

LDXParser::Token LDXParser::next_token(LDXParser::Tokenizer& tokenizer) {
    // If the next character is the end, return the EOF token
    if (tokenizer.cursor_position >= tokenizer.content.size()) {
        return LDXParser::TokenTypes::EOFToken{};
    }

    // Read the next two characters to determine if it's an xml declaration (<?), normal tag
    // (<tag), or text content.
    if (tokenizer.content[tokenizer.cursor_position] == '<') {
        // First ensure the next character is not EOF
        if (++tokenizer.cursor_position >= tokenizer.content.size()) {
            throw std::runtime_error("Unexpected end of input after '<'");
        }

        if (tokenizer.content[tokenizer.cursor_position] == '?') {
            return parse_xml_declaration(tokenizer);
        } else {
            return parse_generic_tag(tokenizer);
        }
    } else {
        return parse_text_content(tokenizer);
    }
}

int main(int argc, char* argv[]) {
    std::string test_ldx_path =
        "/Users/rsingh/Library/CloudStorage/ProtonDrive-singhranbir@proton.me-folder/Simracing "
        "Telemetry/ACE/Audi R8 LMS GT2_preset_r8gt2_mech_1_Mount PanoramaGP_Wed Dec 23 185945 "
        "2026.ldx";

    try {
        LDXParser::Tokenizer tokenizer = LDXParser::initialise_tokenizer(test_ldx_path);
        std::cout << "Tokenizer initialized successfully." << std::endl;
    } catch (const std::runtime_error& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }
}