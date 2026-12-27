#pragma once

#include <string>
#include <map>
#include <variant>
#include <fstream>

namespace xml_tokenizer {

/**
 * @brief Maintains the state of the XML parser tokenizer.
 *
 * The tokenizer contains the XML content as a string and the current cursor position within
 * that content.
 *
 * @note The cursor position is zero-based and indicates the next character to be read.
 */
struct Tokenizer {
    std::string content;
    size_t cursor_position = 0;
};

/**
 * @brief Initializes a tokenizer for the given XML file.
 *
 * Reads the content of the specified file and sets up the tokenizer with the content
 * and an initial cursor position of zero.
 *
 * @param file_path Path to the XML file to be read.
 * @return A Tokenizer initialized with the file content.
 * @throws std::runtime_error If the file cannot be opened.
 */
xml_tokenizer::Tokenizer initialise_tokenizer(const std::string& file_path) {
    std::ifstream file(file_path);
    if (!file.is_open()) {
        throw std::runtime_error("Failed to open file: " + file_path);
    }
    std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    return xml_tokenizer::Tokenizer{content, 0};
}

namespace token_types {

/**
 * @brief Represents the start tag of an XML element.
 *
 * Contains the tag name, its attributes, and whether it is self-closing.
 */
struct StartTag {
    std::string name;
    std::map<std::string, std::string> attributes;
    bool self_closing;
};

/**
 * @brief Represents the end tag of an XML element.
 *
 * Contains the tag name.
 */
struct EndTag {
    std::string name;
};

/**
 * @brief Represents the text content within an XML element.
 *
 * Contains the text content as a string.
 */
struct Text {
    std::string content;
};

/**
 * @brief Represents the XML declaration at the beginning of an XML document.
 *
 * Typically contains the version and encoding information.
 */
struct XMLDeclaration {
    uint8_t version_major;
    uint8_t version_minor;
    std::string encoding;
};

/**
 * @brief Represents a processing instruction within the XML content.
 *
 * Contains the target and data of the processing instruction.
 */
struct ProcessingInstruction {
    std::string target;
    std::string data;
};

/**
 * @brief Represents any unsupported token type within the XML content.
 *
 * This token is used to indicate that the parser encountered a token that it does not support.
 * It is not considered an error, just a way to signal unsupported content.
 */
struct UnsupportedToken {};

/**
 * @brief Represents the end of the XML document.
 *
 * This token is returned when the parser reaches the end of the input content.
 */
struct EOFToken {};
} // namespace token_types

/**
 * @brief Represents a generic token returned by the XML parser.
 *
 * This is a variant type that can hold any of the specific token types defined
 * in the TokenTypes namespace.
 */
typedef std::variant<token_types::StartTag, token_types::EndTag, token_types::Text,
                     token_types::XMLDeclaration, token_types::ProcessingInstruction,
                     token_types::UnsupportedToken, token_types::EOFToken>
    Token;
/**
 * @brief Retrieves the next token from the XML content of the provided tokenizer.
 *
 * @param tokenizer Reference to the tokenizer maintaining the current state of the XML content.
 * @return The next token as a Token variant.
 * @throws std::runtime_error If an unexpected end of input or invalid token is encountered.
 */
xml_tokenizer::Token next_token(xml_tokenizer::Tokenizer& tokenizer);

} // namespace xml_tokenizer