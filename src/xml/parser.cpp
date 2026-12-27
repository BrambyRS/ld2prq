#include <iostream>
#include <fstream>
#include <variant>

#include "xml/parser.hpp"
#include "xml/tokenizer.hpp"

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

    // Print all the tokens for debugging here
    for (const auto& token : tokens) {
        if (std::holds_alternative<xml_tokenizer::token_types::StartTag>(token)) {
            std::cout << "StartTag: " << std::get<xml_tokenizer::token_types::StartTag>(token).name
                      << std::endl;
        } else if (std::holds_alternative<xml_tokenizer::token_types::EndTag>(token)) {
            std::cout << "EndTag: " << std::get<xml_tokenizer::token_types::EndTag>(token).name
                      << std::endl;
        } else if (std::holds_alternative<xml_tokenizer::token_types::Text>(token)) {
            std::cout << "Text: " << std::get<xml_tokenizer::token_types::Text>(token).content
                      << std::endl;
        }
    }

    // Return an empty element for now
    return xml_parser::Element{};
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "Usage: " << argv[0] << " <xml_file_path>" << std::endl;
        return 1;
    }
    std::string file_path = argv[1];
    try {
        xml_parser::Element root = xml_parser::parse(file_path);
        // Do something with the root element if needed
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }
    return 0;
}