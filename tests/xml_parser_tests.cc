#include "xml_parser_tests.h"

#include <iostream>
#include <fstream>
#include <gtest/gtest.h>
#include <libxml++/libxml++.h>

#include "error.h"

#include "tools.h"

using namespace std;

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void XMLParserTests::FillSnippet(std::stringstream &ss) {
  ss << "<" << outer_node_ << ">"
     << "<" << inner_node_ << ">" << inner_content_
     << "</" << inner_node_ << ">"
     << "</" << outer_node_ << ">";
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void XMLParserTests::FillBadSnippet(std::stringstream &ss) {
  ss << "<" << outer_node_ << ">"
     << "</" << outer_node_ << ">";
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void XMLParserTests::FillSchema(std::stringstream &ss) {
  ss << "<grammar xmlns=\"http://relaxng.org/ns/structure/1.0\"" << std::endl
     << "datatypeLibrary=\"http://www.w3.org/2001/XMLSchema-datatypes\">" << std::endl
     << "  " << "<start>" << std::endl
     << "  " << "<element name =\"" << outer_node_ << "\">" << std::endl
     << "  " << "  " << "<element name =\"" << inner_node_ << "\">" << std::endl
     << "  " << "    " << "<text/>" << std::endl
     << "  " << "  " << "</element>" << std::endl
     << "  " << "</element>" << std::endl
     << "  " << "</start>" << std::endl
     << "</grammar>";
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void XMLParserTests::SetUp() {
  inner_node_ = "inside";
  outer_node_ = "outside";
  inner_content_ = "inside_content";
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void XMLParserTests::TearDown() {}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TEST_F(XMLParserTests, WithoutSchema) {
  std::stringstream snippet("");
  FillSnippet(snippet);
  cyclus::XMLParser parser;
  EXPECT_NO_THROW(parser.Init(snippet));
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TEST_F(XMLParserTests, WithSchema) {
  std::stringstream snippet("");
  FillSnippet(snippet);
  stringstream schema("");
  FillSchema(schema);
  cyclus::XMLParser parser;
  EXPECT_NO_THROW(parser.Init(snippet));
  EXPECT_NO_THROW(parser.Validate(schema));
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TEST_F(XMLParserTests, WithError) {
  stringstream snippet("");
  FillBadSnippet(snippet);
  std::stringstream schema("");
  FillSchema(schema);
  cyclus::XMLParser parser;
  EXPECT_NO_THROW(parser.Init(snippet));
  EXPECT_THROW(parser.Validate(schema), cyclus::ValidationError);
}

TEST_F(XMLParserTests, AmbiguousRangeDiagnostic) {
  // Both branches declare the same path. Reporting either bound alone
  // would give the user an incorrect description of the accepted values.
  std::stringstream schema(R"(
    <element xmlns="http://relaxng.org/ns/structure/1.0"
             datatypeLibrary="http://www.w3.org/2001/XMLSchema-datatypes" name="config">
      <choice>
        <element name="value"><data type="int"><param name="maxInclusive">0</param></data></element>
        <element name="value"><data type="int"><param name="minInclusive">5</param></data></element>
      </choice>
    </element>)");
  cyclus::XMLParser parser;
  parser.Init("<config><value>2</value></config>");
  try {
    parser.Validate(schema);
    FAIL() << "Both schema alternatives exclude 2";
  } catch (const cyclus::ValidationError& error) {
    EXPECT_NE(std::string::npos, error.msg().find("/config/value")) << error.what();
    EXPECT_EQ(std::string::npos, error.msg().find("schema requires")) << error.what();
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
TEST_F(XMLParserTests, XInclude) {
  using std::ostream;
  using std::iostream;
  using std::ofstream;
  using std::stringstream;
  // setup file on disk and in-memory snippet
  FileDeleter fd("include_me.xml");
  stringstream fss("");
  FillSnippet(fss);
  ofstream f;
  f.open("include_me.xml");
  f << fss.str();
  f.close();
  stringstream snippet(
    "<document xmlns:xi=\"http://www.w3.org/2003/XInclude\">\n"
    "  <xi:include href=\"include_me.xml\" />\n"
    "</document>\n");

  // load the document
  cyclus::XMLParser parser;
  EXPECT_NO_THROW(parser.Init(snippet));
  xmlpp::Document* doc = parser.Document();

  // test that the subsititution happened
  Glib::ustring obs = doc->write_to_string();
  stringstream exp("");
  exp << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
      << "<document xmlns:xi=\"http://www.w3.org/2003/XInclude\">\n"
      << "  " << fss.str() << "\n"
      << "</document>\n";
  EXPECT_STREQ(exp.str().c_str(), obs.c_str());
}
