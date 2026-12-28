#include <iostream>
#include <fstream>
#include <variant>

#include "xml/parser.hpp"
#include "xml/tokenizer.hpp"

xml_parser::Element element_parser(const std::vector<xml_tokenizer::Token>& tokens, size_t& index) {
    // If the next token is a start tag, get it's name and attributes
    // If the next token is text, assign it's content to the element's text field
    // If the next token is a start tag, call token_walker and push the returned element to the
    // children vector of the current element If the next token is an end tag, return the current
    // element

    xml_parser::Element element;
    if (std::holds_alternative<xml_tokenizer::token_types::StartTag>(tokens[index])) {
        element.name = std::get<xml_tokenizer::token_types::StartTag>(tokens[index]).name;
        element.attributes =
            std::get<xml_tokenizer::token_types::StartTag>(tokens[index]).attributes;

        // If the start tag is self closing, we are done with this element
        if (std::get<xml_tokenizer::token_types::StartTag>(tokens[index]).self_closing) {
            index++; // Move past the self-closing start tag
            return element;
        }

        index++; // Move to the next token after the start tag

        // There can be either a single text node or multiple child elements
        while (index < tokens.size()) {
            if (std::holds_alternative<xml_tokenizer::token_types::Text>(tokens[index])) {
                element.text = std::get<xml_tokenizer::token_types::Text>(tokens[index]).content;
                index++; // Move to the next token after the text
            } else if (std::holds_alternative<xml_tokenizer::token_types::StartTag>(
                           tokens[index])) {
                element.children.push_back(element_parser(tokens, index));
            } else if (std::holds_alternative<xml_tokenizer::token_types::EndTag>(tokens[index])) {
                index++; // Move past the end tag
                return element;
            } else {
                throw std::runtime_error("Unexpected token at index " + std::to_string(index));
            }
        }

    } else {
        throw std::runtime_error("Expected start tag at index " + std::to_string(index));
    }

    // If we reach here, it means we didn't encounter an end tag for the current element
    throw std::runtime_error("Expected end tag for element " + element.name + " at index " +
                             std::to_string(index));
}

xml_parser::Element xml_parser::parse(const std::string& file_path) {
    std::ifstream file(file_path);
    if (!file.is_open()) {
        throw std::runtime_error("Failed to open XML file: " + file_path);
    }

    xml_tokenizer::Tokenizer tokenizer = xml_tokenizer::initialise_tokenizer(file_path);

    std::vector<xml_tokenizer::Token> tokens;

    while (true) {
        try {
            xml_tokenizer::Token token = xml_tokenizer::next_token(tokenizer);
            if (std::holds_alternative<xml_tokenizer::token_types::EOFToken>(token)) {
                break;
            }
            tokens.push_back(token);
        } catch (const std::exception& e) {
            throw std::runtime_error("Failed to tokenize XML content: " + std::string(e.what()));
        }
    }

    // Start parsing from the first token
    size_t index = 1;
    return element_parser(tokens, index);
}

void print_element(const xml_parser::Element& element, int indent = 0) {
    for (int i = 0; i < indent; ++i) {
        std::cout << "  ";
    }
    std::cout << "Element: " << element.name << std::endl;

    for (const auto& attr : element.attributes) {
        for (int i = 0; i < indent + 1; ++i) {
            std::cout << "  ";
        }
        std::cout << "Attribute: " << attr.first << " = " << attr.second << std::endl;
    }

    if (!element.text.empty()) {
        for (int i = 0; i < indent + 1; ++i) {
            std::cout << "  ";
        }
        std::cout << "Text: " << element.text << std::endl;
    }
    for (const auto& child : element.children) {
        print_element(child, indent + 1);
    }
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "Usage: " << argv[0] << " <xml_file_path>" << std::endl;
        return 1;
    }
    std::string file_path = argv[1];
    try {
        xml_parser::Element root = xml_parser::parse(file_path);
        std::cout << "Root element: " << root.name << std::endl;
        print_element(root);

    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }
    return 0;
}