#include <iostream>

#include "xml/tokenizer.hpp"

/**
 * @brief Finds the end of an XML tag, taking into account quoted attribute values
 *
 * @param tokenizer The tokenizer containing the XML content
 * @return The position of the '>' character that ends the tag
 * @throws std::runtime_error if the end of the tag is not found before the end of the content
 */
size_t find_tag_end(XMLParser::Tokenizer& tokenizer) {

    size_t pos = tokenizer.cursor_position;

    // State to track whether we are inside a quoted attribute value or CDATA section
    bool in_quote = false;
    char quote_char = '\0';
    bool in_cdata = false;

    while (pos < tokenizer.content.size()) {
        char c = tokenizer.content[pos];
        if (c == '>' && !in_quote && !in_cdata) {
            return pos;
        }

        // If we are not in a quote or CDATA, check for '>'
        // or if a quote or CDATA section is starting
        if (!in_quote && !in_cdata) {
            if (c == '>') {
                return pos;
            } else if (c == '"' || c == '\'') {
                in_quote = true;
                quote_char = c;
            } else if (tokenizer.content.substr(pos, 9) == "<![CDATA[") {
                in_cdata = true;
                pos += 8; // Move past "<![CDATA["
            }
        } else if (in_quote &&
                   c == quote_char) { // If we are in a quote, check if it's the closing quote
            in_quote = false;
            quote_char = '\0';
        } else if (in_cdata &&
                   tokenizer.content.substr(pos, 3) ==
                       "]]>") { // If we are in CDATA, check for the end of the CDATA section
            in_cdata = false;
            pos += 2; // Move past "]]>"
            return pos;
        }

        pos++;
    }

    throw std::runtime_error("End of tag not found before end of content");
}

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

std::string parse_processing_instruction_target(XMLParser::Tokenizer& tokenizer, size_t tag_end) {

    tokenizer.cursor_position += 2; // Skip '<?'

    size_t start = tokenizer.cursor_position;
    while (tokenizer.cursor_position < tag_end &&
           tokenizer.content[tokenizer.cursor_position] != ' ' &&
           tokenizer.content[tokenizer.cursor_position] != '?') {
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
 * @throws std::runtime_error if the XML declaration is invalid or malformed
 */
XMLParser::TokenTypes::XMLDeclaration parse_xml_declaration(XMLParser::Tokenizer& tokenizer,
                                                            size_t tag_end) {

    std::map<std::string, std::string> attributes = parse_attributes(tokenizer, tag_end);

    // Version is a required attribute in the XML declaration
    if (attributes.find("version") == attributes.end()) {
        throw std::runtime_error("Invalid XML declaration: missing version attribute");
    }

    // Check that the version is not empty
    std::string version = attributes["version"];
    if (version.empty()) {
        throw std::runtime_error("Invalid XML declaration: empty version attribute");
    }

    // Extract major and minor version numbers from the version string
    size_t dot_post = version.find('.');
    if (dot_post == std::string::npos) {
        throw std::runtime_error("Invalid XML declaration: malformed version attribute");
    }
    std::string major_version_string = version.substr(0, dot_post);
    std::string minor_version_string = version.substr(dot_post + 1);

    uint8_t major_version = static_cast<uint8_t>(std::stoi(major_version_string));
    uint8_t minor_version = static_cast<uint8_t>(std::stoi(minor_version_string));

    // Encoding is an optional attribute in the XML declaration
    std::string encoding;
    if (attributes.find("encoding") != attributes.end()) {
        encoding = attributes["encoding"];
    }

    // Increment the cursor to move past the closing '>'
    tokenizer.cursor_position++;
    return XMLParser::TokenTypes::XMLDeclaration{major_version, minor_version, encoding};
}

/**
 * @brief Parses a generic tag from the tokenizer
 */
XMLParser::Token parse_generic_tag(XMLParser::Tokenizer& tokenizer, size_t tag_end) {

    // If the second character after '<' is '/', it's an end tag
    bool is_end_tag = tokenizer.content[tokenizer.cursor_position + 1] == '/';
    bool is_self_closing = false;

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
    // Skip any leading whitespace or newline characters before determining the next token
    while (tokenizer.cursor_position < tokenizer.content.size() &&
           (tokenizer.content[tokenizer.cursor_position] == ' ' ||
            tokenizer.content[tokenizer.cursor_position] == '\t' ||
            tokenizer.content[tokenizer.cursor_position] == '\n' ||
            tokenizer.content[tokenizer.cursor_position] == '\r')) {
        tokenizer.cursor_position++;
    }

    // If the next character is the end, return the EOF token
    if (tokenizer.cursor_position >= tokenizer.content.size()) {
        return XMLParser::TokenTypes::EOFToken{};
    }

    // Check if the current character is the start of a tag ('<') or text content
    if (tokenizer.content[tokenizer.cursor_position] == '<') {

        // Scan through to find the end of the tag ('>')
        size_t tag_end = find_tag_end(tokenizer);

        // Check if it's:
        // - A processing instruction ('<?')
        // - A comment ('<!--')
        // - CDATA section ('<![CDATA[')
        // - DOCTYPE declaration ('<!DOCTYPE')
        // - Otherwise assume it's a generic start tag ('<tag>') or an end tag ('</tag>')

        // First check that there is at least one more character after '<'
        if (tokenizer.cursor_position + 1 >= tokenizer.content.size()) {
            throw std::runtime_error("Unexpected end of input after '<'");
        }

        if (tokenizer.content[tokenizer.cursor_position + 1] == '?') {

            // Check if it's a processing instruction or xml declaration('<?')
            std::string pi_target = parse_processing_instruction_target(tokenizer, tag_end);
            if (pi_target == "xml") {
                return parse_xml_declaration(tokenizer, tag_end);
            } else {
                // We already have the target and the rest up to the closing '>' is data
                std::string data = tokenizer.content.substr(tokenizer.cursor_position,
                                                            tag_end - tokenizer.cursor_position);
                tokenizer.cursor_position = tag_end + 1; // Move past the closing '>'
                return XMLParser::TokenTypes::ProcessingInstruction{pi_target, data};
            }
        } else if (tokenizer.content[tokenizer.cursor_position + 1] == '!') {
            // Check if it's a comment
            if (tokenizer.content.substr(tokenizer.cursor_position, 4) == "<!--") {
                // Find the end of the comment to skip it
                size_t comment_end = tokenizer.content.find("-->", tokenizer.cursor_position);
                if (comment_end == std::string::npos) {
                    throw std::runtime_error("Unexpected end of input inside comment");
                }
                tokenizer.cursor_position = comment_end + 3; // Move past the closing '-->'
                return XMLParser::TokenTypes::UnsupportedToken{};
            } else {
                // Find the end tag and skip this element, it's not supported
                size_t end_tag = tokenizer.content.find('>', tokenizer.cursor_position);
                if (end_tag == std::string::npos) {
                    throw std::runtime_error(
                        "Unexpected end of input inside declaration starting with '!'");
                }
                tokenizer.cursor_position = end_tag + 1; // Move past the closing '>'
                return XMLParser::TokenTypes::UnsupportedToken{};
            }
        } else {
            return parse_generic_tag(tokenizer, tag_end);
        }
    } else { // If it's not a tag or newline, parse it as text content
        return parse_text_content(tokenizer);
    }
}

int main(int argc, char* argv[]) {
    std::string test_ldx_path = "/Users/rsingh/Repos/ld2prq/test/advanced.xml";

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
                const uint8_t major_version =
                    std::get<XMLParser::TokenTypes::XMLDeclaration>(token).version_major;
                const uint8_t minor_version =
                    std::get<XMLParser::TokenTypes::XMLDeclaration>(token).version_minor;
                const std::string encoding =
                    std::get<XMLParser::TokenTypes::XMLDeclaration>(token).encoding;
                std::cout << "XML Declaration: version=" << static_cast<int>(major_version) << "."
                          << static_cast<int>(minor_version) << " encoding=" << encoding
                          << std::endl;
            } else if (std::holds_alternative<XMLParser::TokenTypes::ProcessingInstruction>(
                           token)) {
                std::cout << "Processing Instruction found." << std::endl;
                const std::string target =
                    std::get<XMLParser::TokenTypes::ProcessingInstruction>(token).target;
                const std::string data =
                    std::get<XMLParser::TokenTypes::ProcessingInstruction>(token).data;
                std::cout << "Processing Instruction: target=" << target << " data=" << data
                          << std::endl;
            }

            else if (std::holds_alternative<XMLParser::TokenTypes::Text>(token)) {
                std::cout << "Text content found: "
                          << std::get<XMLParser::TokenTypes::Text>(token).content << std::endl;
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