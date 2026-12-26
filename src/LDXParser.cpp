#include <iostream>

#include "LDXParser.hpp"

/**
 * @brief Parses the tag name from a given XML tag content string
 *
 * @param tokenizer The tokenizer containing the XML content
 * @param tag_end The end position of the tag content to parse
 * @return The name of the tag
 */
std::string parse_tag_name(XMLParser::Tokenizer& tokenizer, size_t tag_end) {

    // Skip '<'
    if (tokenizer.content[tokenizer.cursor_position] == '<') {
        tokenizer.cursor_position++;
    }

    // Skip '/' if it's an end tag
    if (tokenizer.content[tokenizer.cursor_position] == '/') {
        tokenizer.cursor_position++;
    }

    // Read until we hit a space or '>'
    size_t start = tokenizer.cursor_position;
    while (tokenizer.cursor_position < tag_end &&
           tokenizer.content[tokenizer.cursor_position] != ' ' &&
           tokenizer.content[tokenizer.cursor_position] != '>') {
        tokenizer.cursor_position++;
    }

    return tokenizer.content.substr(start, tokenizer.cursor_position - start);
}

/**
 * @brief Parses attributes from an XML tag
 *
 * @param tokenizer The tokenizer containing the XML content
 * @param tag_end The end position of the tag content to parse
 * @return A map of attribute names to their values
 *
 */
std::map<std::string, std::string> parse_attributes(XMLParser::Tokenizer& tokenizer,
                                                    size_t tag_end) {

    std::map<std::string, std::string> attributes;

    // Return quickly if the next character is '>' closes the tag (no attributes to parse)
    if (tokenizer.content[tokenizer.cursor_position] == '>') {
        return attributes;
    }

    // Parser state variables
    uint8_t state = 0; // 0 = none, 1 = in_key, 2 = in_value && !in_quote, 3 = in_value && in_quote
    char quote_char = '\0';
    size_t content_start;
    size_t content_length = 0;

    std::string key;
    std::string value;

    while (tokenizer.cursor_position < tag_end) {

        switch (state) {
        case 0:
            // If we are in state 0 and encounter a non-whitespace character
            // move to the in_key state
            if (tokenizer.content[tokenizer.cursor_position] != ' ') {
                state = 1; // in_key
                content_start = tokenizer.cursor_position;
                content_length = 0;
            }
            break;
        case 1:
            // If we are in state 1 and encounter a space or '=' character,
            // we have reached the end of the key so we change to the in_value && !in_quote state
            // Otherwise we increment the content length
            if (tokenizer.content[tokenizer.cursor_position] == ' ' ||
                tokenizer.content[tokenizer.cursor_position] == '=') {
                key = tokenizer.content.substr(content_start, content_length);
                state = 2; // in_value && !in_quote
            }
            break;
        case 2:
            // If we are in state 2, we need to look for the first quote character
            // to move to the in_value && in_quote state
            if (tokenizer.content[tokenizer.cursor_position] == '"' ||
                tokenizer.content[tokenizer.cursor_position] == '\'') {
                quote_char = tokenizer.content[tokenizer.cursor_position];
                state = 3; // in_value && in_quote
                content_start =
                    ++tokenizer.cursor_position; // Skip past the opening quote character
                content_length = 0;
            }
            break;
        case 3:
            // If we are in state 3, we are looking for the closing quote character
            // We save the key-value pair once we find it and reset to the none state
            if (tokenizer.content[tokenizer.cursor_position] == quote_char) {
                value = tokenizer.content.substr(content_start, content_length);
                attributes[key] = value;
                key.clear();
                value.clear();
                state = 0; // back to none
            }
        }

        // Advance the cursor and content length
        tokenizer.cursor_position++;
        content_length++;
    }

    return attributes;
}

/**
 * @brief Parses an XML declaration from the tokenizer
 *
 * @param tokenizer The tokenizer containing the XML content
 * @return An XMLDeclaration token
 */
XMLParser::TokenTypes::XMLDeclaration parse_xml_declaration(XMLParser::Tokenizer& tokenizer) {
    // For now, just find the closing '?>' and return an empty XMLDeclaration token

    while (tokenizer.content[tokenizer.cursor_position] != '>') {
        tokenizer.cursor_position++;

        if (tokenizer.cursor_position >= tokenizer.content.size()) {
            throw std::runtime_error("Unexpected end of input while parsing XML declaration");
        }
    }

    // If we found the closing bracket but it's not preceded by a '?',
    // the XML declaration is invalid
    if (tokenizer.cursor_position > 0 && tokenizer.content[tokenizer.cursor_position - 1] != '?') {
        throw std::runtime_error("Invalid XML declaration");
    }

    // Increment the cursor to move past the closing '>'
    tokenizer.cursor_position++;
    return XMLParser::TokenTypes::XMLDeclaration{};
}

/**
 * @brief Parses a generic tag from the tokenizer
 */
XMLParser::Token parse_generic_tag(XMLParser::Tokenizer& tokenizer) {

    // If the second character after '<' is '/', it's an end tag
    bool is_end_tag = tokenizer.content[tokenizer.cursor_position] == '/';
    bool is_self_closing = false;

    size_t tag_end = tokenizer.cursor_position;

    // Find the closing '>' of the tag
    while (tokenizer.content[tag_end] != '>') {
        tag_end++;

        if (tag_end >= tokenizer.content.size()) {
            throw std::runtime_error("Unexpected end of input while parsing XML declaration");
        }
    }

    // Check if it's self-closing
    if (tokenizer.content[tag_end - 1] == '/') {
        is_self_closing = true;
    }

    // First read to find the name, this advances the cursor
    std::string tag_name = parse_tag_name(tokenizer, tag_end);
    // Then read the attributes, this also advances the cursor
    std::map<std::string, std::string> attributes = parse_attributes(tokenizer, tag_end);

    // Increment the cursor to move past the closing '>'
    tokenizer.cursor_position++;

    // An end tag can't also be self-closing
    if (is_end_tag && is_self_closing) {
        throw std::runtime_error("Invalid XML: end tag cannot be self-closing");
    }

    if (is_end_tag) {
        return XMLParser::TokenTypes::EndTag{tag_name};
    } else {
        return XMLParser::TokenTypes::StartTag{tag_name, attributes, is_self_closing};
    }
}

/**
 * @brief Parses text content from the tokenizer
 */
XMLParser::TokenTypes::Text parse_text_content(XMLParser::Tokenizer& tokenizer) {
    size_t start = tokenizer.cursor_position;
    // Find next '<'
    while (tokenizer.content[tokenizer.cursor_position] != '<') {
        tokenizer.cursor_position++;
        // If the content ends before we find an end tag, throw an error
        if (tokenizer.cursor_position >= tokenizer.content.size()) {
            throw std::runtime_error("Unexpected end of input while parsing text content");
        }
    }

    // Increment the cursor to move past the last character of the text content
    // AFTER extracting the substring, increment the cursor to move past the last character
    return XMLParser::TokenTypes::Text{
        tokenizer.content.substr(start, tokenizer.cursor_position - start)};
}

XMLParser::Token XMLParser::next_token(XMLParser::Tokenizer& tokenizer) {
    // If the next character is the end, return the EOF token
    if (tokenizer.cursor_position >= tokenizer.content.size()) {
        return XMLParser::TokenTypes::EOFToken{};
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
    std::string test_ldx_path = "/Users/rsingh/Repos/ld2prq/test/basic.xml";

    XMLParser::Tokenizer tokenizer;

    try {
        tokenizer = XMLParser::initialise_tokenizer(test_ldx_path);
        std::cout << "Tokenizer initialized successfully." << std::endl;
    } catch (const std::runtime_error& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }

    try {
        while (true) {
            std::cout << "Fetching next token at " << tokenizer.cursor_position << std::endl;
            XMLParser::Token token = XMLParser::next_token(tokenizer);

            if (std::holds_alternative<XMLParser::TokenTypes::XMLDeclaration>(token)) {
                std::cout << "XML Declaration found." << std::endl;
            } else if (std::holds_alternative<XMLParser::TokenTypes::Text>(token)) {
                std::cout << "Text content found." << std::endl;
            } else if (std::holds_alternative<XMLParser::TokenTypes::StartTag>(token)) {
                std::cout << "Start tag '" << std::get<XMLParser::TokenTypes::StartTag>(token).name
                          << "' found." << std::endl;
                for (const auto& [key, value] :
                     std::get<XMLParser::TokenTypes::StartTag>(token).attributes) {
                    std::cout << "  Attribute '" << key << "' = '" << value << "'" << std::endl;
                }
            } else if (std::holds_alternative<XMLParser::TokenTypes::EndTag>(token)) {
                std::cout << "End tag '" << std::get<XMLParser::TokenTypes::EndTag>(token).name
                          << "' found." << std::endl;
            }
            if (std::holds_alternative<XMLParser::TokenTypes::EOFToken>(token)) {
                break;
            }
        }
        std::cout << "Parsing completed successfully." << std::endl;
    } catch (const std::runtime_error& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }
}