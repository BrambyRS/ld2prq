#include <iostream>

#include "LDXParser.hpp"

/**
 * @brief Parses an XML declaration from the tokenizer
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

    // For now, just find the closing '>' and return an empty StartTag or EndTag token
    while (tokenizer.content[tokenizer.cursor_position] != '>') {
        tokenizer.cursor_position++;

        if (tokenizer.cursor_position >= tokenizer.content.size()) {
            throw std::runtime_error("Unexpected end of input while parsing XML declaration");
        }
    }

    if (tokenizer.content[tokenizer.cursor_position - 1] == '/') {
        is_self_closing = true;
    }

    // Increment the cursor to move past the closing '>'
    tokenizer.cursor_position++;

    // An end tag can't also be self-closing
    if (is_end_tag && is_self_closing) {
        throw std::runtime_error("Invalid XML: end tag cannot be self-closing");
    }

    if (is_end_tag) {
        return XMLParser::TokenTypes::EndTag{};
    } else {
        return XMLParser::TokenTypes::StartTag{};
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
            } else if (std::holds_alternative<XMLParser::TokenTypes::StartTag>(token) ||
                       std::holds_alternative<XMLParser::TokenTypes::EndTag>(token)) {
                std::cout << "Generic tag found." << std::endl;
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