#include "scriptbuilder.h"
#include <vector>
#include <cstdlib>
#include <cstdio>
#include <assert.h>
#ifdef _WIN32
#include <windows.h> // MultiByteToWideChar()
#endif
using namespace std;

#include <stdio.h>
#if defined(_MSC_VER) && !defined(_WIN32_WCE) && !defined(__S3E__)
#include <direct.h>
#endif
#ifdef _WIN32_WCE
#include <windows.h> // For GetModuleFileName()
#endif

#if defined(__S3E__) || defined(__APPLE__) || defined(__GNUC__)
#include <unistd.h> // For getcwd()
#endif

BEGIN_AS_NAMESPACE

// Helper functions
static string GetCurrentDir();
static string GetAbsolutePath(const string &path);


CScriptBuilder::CScriptBuilder()
{
	engine = 0;
	module = 0;

	includeCallback = 0;
	includeParam = 0;

	pragmaCallback = 0;
	pragmaParam = 0;
}

void CScriptBuilder::SetIncludeCallback(INCLUDECALLBACK_t callback, void *userParam)
{
	includeCallback = callback;
	includeParam   = userParam;
}

void CScriptBuilder::SetPragmaCallback(PRAGMACALLBACK_t callback, void *userParam)
{
	pragmaCallback = callback;
	pragmaParam = userParam;
}

int CScriptBuilder::StartNewModule(asIScriptEngine *inEngine, const char *moduleName)
{
	if(inEngine == 0 ) return -1;

	engine = inEngine;
	module = inEngine->GetModule(moduleName, asGM_ALWAYS_CREATE);
	if( module == 0 )
		return -1;

	ClearAll();

	return 0;
}

asIScriptEngine *CScriptBuilder::GetEngine()
{
	return engine;
}

asIScriptModule *CScriptBuilder::GetModule()
{
	return module;
}

unsigned int CScriptBuilder::GetSectionCount() const
{
	return (unsigned int)(includedScripts.size());
}

string CScriptBuilder::GetSectionName(unsigned int idx) const
{
	if( idx >= includedScripts.size() ) return "";

#ifdef _WIN32
	set<string, ci_less>::const_iterator it = includedScripts.begin();
#else
	set<string>::const_iterator it = includedScripts.begin();
#endif
	while( idx-- > 0 ) it++;
	return *it;
}

// Returns 1 if the section was included
// Returns 0 if the section was not included because it had already been included before
// Returns <0 if there was an error
int CScriptBuilder::AddSectionFromFile(const char *filename)
{
	// The file name stored in the set should be the fully resolved name because
	// it is possible to name the same file in multiple ways using relative paths.
	string fullpath = GetAbsolutePath(filename);

	if( IncludeIfNotAlreadyIncluded(fullpath.c_str()) )
	{
		int r = LoadScriptSection(fullpath.c_str());
		if( r < 0 )
			return r;
		else
			return 1;
	}

	return 0;
}

// Returns 1 if the section was included
// Returns 0 if the section was not included because it had already been included before
// Returns <0 if there was an error
int CScriptBuilder::AddSectionFromMemory(const char *sectionName, const char *scriptCode, unsigned int scriptLength, int lineOffset)
{
	if( IncludeIfNotAlreadyIncluded(sectionName) )
	{
		int r = ProcessScriptSection(scriptCode, scriptLength, sectionName, lineOffset);
		if( r < 0 )
			return r;
		else
			return 1;
	}

	return 0;
}

int CScriptBuilder::BuildModule()
{
	return Build();
}

void CScriptBuilder::DefineWord(const char *word)
{
	DefineWord(word, "");
}

void CScriptBuilder::DefineWord(const char *word, const char *value)
{
	SMacro macro;
	macro.value = value ? value : "";
	applicationWords[word] = macro;
	definedWords[word] = macro;
}

void CScriptBuilder::UnDefineWord(const char *word)
{
	applicationWords.erase(word);
	definedWords.erase(word);
}

bool CScriptBuilder::IsWordDefined(const char *word, string *outValue) const
{
	map<string, SMacro>::const_iterator it = definedWords.find(word);
	if( it == definedWords.end() )
		return false;
	if( outValue )
		*outValue = it->second.value;
	return true;
}

void CScriptBuilder::ClearAll()
{
	includedScripts.clear();

	// What the previous module's scripts defined doesn't carry over
	definedWords = applicationWords;

#if AS_PROCESS_METADATA == 1
	currentClass = "";
	currentNamespace = "";

	foundDeclarations.clear();

	typeMetadataMap.clear();
	funcMetadataMap.clear();
	varMetadataMap.clear();
	classMetadataMap.clear();
#endif
}

bool CScriptBuilder::IncludeIfNotAlreadyIncluded(const char *filename)
{
	string scriptFile = filename;
	if( includedScripts.find(scriptFile) != includedScripts.end() )
	{
		// Already included
		return false;
	}

	// Add the file to the set of included sections
	includedScripts.insert(scriptFile);

	return true;
}

int CScriptBuilder::LoadScriptSection(const char* filename)
{
	// Open the script file
	string scriptFile = filename;
#if _MSC_VER >= 1500 && !defined(__S3E__)
  #ifdef _WIN32
	// Convert the filename from UTF8 to UTF16
	wchar_t bufUTF16_name[10000] = {0};
	wchar_t bufUTF16_mode[10] = {0};
	MultiByteToWideChar(CP_UTF8, 0, filename, -1, bufUTF16_name, 10000);
	MultiByteToWideChar(CP_UTF8, 0, "rb", -1, bufUTF16_mode, 10);

	FILE *f = 0;
	_wfopen_s(&f, bufUTF16_name, bufUTF16_mode);
  #else
	FILE* f = 0;
	fopen_s(&f, scriptFile.c_str(), "rb");
  #endif
#else
	FILE *f = fopen(scriptFile.c_str(), "rb");
#endif
	if( f == 0 )
	{
		// Write a message to the engine's message callback
		string msg = "Failed to open script file '" + GetAbsolutePath(scriptFile) + "'";
		engine->WriteMessage(filename, 0, 0, asMSGTYPE_ERROR, msg.c_str());

		// TODO: Write the file where this one was included from

		return -1;
	}

	// Determine size of the file
	fseek(f, 0, SEEK_END);
	int len = ftell(f);
	fseek(f, 0, SEEK_SET);

	// On Win32 it is possible to do the following instead
	// int len = _filelength(_fileno(f));

	// Read the entire file
	string code;
	size_t c = 0;
	if( len > 0 )
	{
		code.resize(len);
		c = fread(&code[0], len, 1, f);
	}

	fclose(f);

	if( c == 0 && len > 0 )
	{
		// Write a message to the engine's message callback
		string msg = "Failed to load script file '" + GetAbsolutePath(scriptFile) + "'";
		engine->WriteMessage(filename, 0, 0, asMSGTYPE_ERROR, msg.c_str());
		return -1;
	}

	// Process the script section even if it is zero length so that the name is registered
	return ProcessScriptSection(code.c_str(), (unsigned int)(code.length()), filename, 0);
}

int CScriptBuilder::ProcessScriptSection(const char *script, unsigned int length, const char *sectionname, int lineOffset)
{
	vector<string> includes;

	// Perform a superficial parsing of the script first to store the metadata
	if( length )
		modifiedScript.assign(script, length);
	else
		modifiedScript = script;

	// First run the preprocessor: conditional compilation, macros, and the directives other than #include and
	// #pragma, which are handled below
	if( Preprocess(sectionname, lineOffset) < 0 )
		return -1;

	unsigned int pos = 0;

#if AS_PROCESS_METADATA == 1
	// Preallocate memory
	string name, declaration;
	vector<string> metadata;
	declaration.reserve(100);
#endif

	// Then check for meta data and pre-processor directives
	pos = 0;
	while( pos < modifiedScript.size() )
	{
		asUINT len = 0;
		asETokenClass t = engine->ParseToken(&modifiedScript[pos], modifiedScript.size() - pos, &len);
		if( t == asTC_COMMENT || t == asTC_WHITESPACE )
		{
			pos += len;
			continue;
		}
		string token;
		token.assign(&modifiedScript[pos], len);

#if AS_PROCESS_METADATA == 1
		// Skip possible decorators before class and interface declarations
		if (token == "shared" || token == "abstract" || token == "mixin" || token == "external")
		{
			pos += len;
			continue;
		}

		// Check if class or interface so the metadata for members can be gathered
		if( currentClass == "" && (token == "class" || token == "interface") )
		{
			// Get the identifier after "class"
			do
			{
				pos += len;
				if( pos >= modifiedScript.size() )
				{
					t = asTC_UNKNOWN;
					break;
				}
				t = engine->ParseToken(&modifiedScript[pos], modifiedScript.size() - pos, &len);
			} while(t == asTC_COMMENT || t == asTC_WHITESPACE);

			if( t == asTC_IDENTIFIER )
			{
				currentClass = modifiedScript.substr(pos,len);

				// Search until first { or ; is encountered
				while( pos < modifiedScript.length() )
				{
					engine->ParseToken(&modifiedScript[pos], modifiedScript.size() - pos, &len);

					// If start of class section encountered stop
					if( modifiedScript[pos] == '{' )
					{
						pos += len;
						break;
					}
					else if (modifiedScript[pos] == ';')
					{
						// The class declaration has ended and there are no children
						currentClass = "";
						pos += len;
						break;
					}

					// Check next symbol
					pos += len;
				}
			}

			continue;
		}

		// Check if end of class
		if( currentClass != "" && token == "}" )
		{
			currentClass = "";
			pos += len;
			continue;
		}

		// Check if namespace so the metadata for members can be gathered
		if( token == "namespace" )
		{
			// Get the scope after "namespace". It can be composed of multiple nested namespaces, e.g. A::B::C
			// Keep track of the number of nested namespace scopes are declared for each block
			int nestedNamespaces = 0;
			do
			{
				do
				{
					pos += len;
					t = engine->ParseToken(&modifiedScript[pos], modifiedScript.size() - pos, &len);
				} while (t == asTC_COMMENT || t == asTC_WHITESPACE);

				if (t == asTC_IDENTIFIER)
				{
					if (currentNamespace != "")
						currentNamespace += "::";
					currentNamespace += modifiedScript.substr(pos, len);
					nestedNamespaces++;
				}
			} while (t == asTC_IDENTIFIER || (t == asTC_KEYWORD && modifiedScript.substr(pos, len) == "::"));
			currentNamespaceStack.push_back(nestedNamespaces);

			// Search until first { is encountered
			while( pos < modifiedScript.length() )
			{
				engine->ParseToken(&modifiedScript[pos], modifiedScript.size() - pos, &len);

				// If start of namespace section encountered stop
				if( modifiedScript[pos] == '{' )
				{
					pos += len;
					break;
				}

				// Check next symbol
				pos += len;
			}

			continue;
		}

		// Check if end of namespace
		if( currentNamespace != "" && token == "}" )
		{
			assert(currentNamespaceStack.size() > 0);
			int nestedNamespaces = currentNamespaceStack[currentNamespaceStack.size()-1];
			currentNamespaceStack.pop_back();
			while (nestedNamespaces-- > 0)
			{
				size_t found = currentNamespace.rfind("::");
				if (found != string::npos)
				{
					currentNamespace.erase(found);
				}
				else
				{
					currentNamespace = "";
				}
			}
			pos += len;
			continue;
		}

		// Is this the start of metadata?
		if( token == "[" )
		{
			// Get the metadata string
			pos = ExtractMetadata(pos, metadata);

			// Determine what this metadata is for
			int type;
			ExtractDeclaration(pos, name, declaration, type);

			// Store away the declaration in a map for lookup after the build has completed
			if( type > 0 )
			{
				SMetadataDecl decl(metadata, name, declaration, type, currentClass, currentNamespace);
				foundDeclarations.push_back(decl);
			}
		}
		else
#endif
		// Is this a preprocessor directive?
		if( token == "#" && (pos + 1 < modifiedScript.size()) )
		{
			int start = pos++;

			t = engine->ParseToken(&modifiedScript[pos], modifiedScript.size() - pos, &len);
			if (t == asTC_IDENTIFIER)
			{
				token.assign(&modifiedScript[pos], len);
				if (token == "include")
				{
					pos += len;
					t = engine->ParseToken(&modifiedScript[pos], modifiedScript.size() - pos, &len);
					if (t == asTC_WHITESPACE)
					{
						pos += len;
						t = engine->ParseToken(&modifiedScript[pos], modifiedScript.size() - pos, &len);
					}

					if (t == asTC_VALUE && len > 2 && (modifiedScript[pos] == '"' || modifiedScript[pos] == '\''))
					{
						// Get the include file
						string includefile;
						includefile.assign(&modifiedScript[pos + 1], len - 2);
						pos += len;

						// Make sure the includeFile doesn't contain any line breaks
						size_t p = includefile.find('\n');
						if (p != string::npos)
						{
							string str = "Invalid file name for #include; it contains a line-break: '" + includefile.substr(0, p) + "'";
							engine->WriteMessage(sectionname, LineOfPosition(start) + lineOffset, 1, asMSGTYPE_ERROR, str.c_str());
						}
						else
						{
							// Store it for later processing
							includes.push_back(includefile);

							// Overwrite the include directive with space characters to avoid compiler error
							OverwriteCode(start, pos - start);
						}
					}
				}
				else if (token == "pragma")
				{
					// Read until the end of the line
					pos += len;
					for (; pos < modifiedScript.size() && modifiedScript[pos] != '\n'; pos++);

					// Call the pragma callback
					string pragmaText(&modifiedScript[start + 7], pos - start - 7);
					int r = pragmaCallback ? pragmaCallback(pragmaText, *this, pragmaParam) : -1;
					if (r < 0)
					{
						engine->WriteMessage(sectionname, LineOfPosition(start) + lineOffset, 1, asMSGTYPE_ERROR, "Invalid #pragma directive");
						return r;
					}

					// Overwrite the pragma directive with space characters to avoid compiler error
					OverwriteCode(start, pos - start);
				}
			}
			else
			{
				// Check for lines starting with #!, e.g. shebang interpreter directive. These will be treated as comments and removed by the preprocessor
				if (modifiedScript[pos] == '!')
				{
					// Read until the end of the line
					pos += len;
					for (; pos < modifiedScript.size() && modifiedScript[pos] != '\n'; pos++);

					// Overwrite the directive with space characters to avoid compiler error
					OverwriteCode(start, pos - start);
				}
			}
		}
		// Don't search for metadata/includes within statement blocks or between tokens in statements
		else
		{
			pos = SkipStatement(pos);
		}
	}

	// Build the actual script
	engine->SetEngineProperty(asEP_COPY_SCRIPT_SECTIONS, true);
	module->AddScriptSection(sectionname, modifiedScript.c_str(), modifiedScript.size(), lineOffset);

	if( includes.size() > 0 )
	{
		// If the callback has been set, then call it for each included file
		if( includeCallback )
		{
			for( int n = 0; n < (int)includes.size(); n++ )
			{
				int r = includeCallback(includes[n].c_str(), sectionname, this, includeParam);
				if( r < 0 )
					return r;
			}
		}
		else
		{
			// By default we try to load the included file from the relative directory of the current file

			// Determine the path of the current script so that we can resolve relative paths for includes
			string path = sectionname;
			size_t posOfSlash = path.find_last_of("/\\");
			if( posOfSlash != string::npos )
				path.resize(posOfSlash+1);
			else
				path = "";

			// Load the included scripts
			for( int n = 0; n < (int)includes.size(); n++ )
			{
				// If the include is a relative path, then prepend the path of the originating script
				if( includes[n].find_first_of("/\\") != 0 &&
					includes[n].find_first_of(":") == string::npos )
				{
					includes[n] = path + includes[n];
				}

				// Include the script section
				int r = AddSectionFromFile(includes[n].c_str());
				if( r < 0 )
					return r;
			}
		}
	}

	return 0;
}

int CScriptBuilder::Build()
{
	int r = module->Build();
	if( r < 0 )
		return r;

#if AS_PROCESS_METADATA == 1
	// After the script has been built, the metadata strings should be
	// stored for later lookup by function id, type id, and variable index
	for( int n = 0; n < (int)foundDeclarations.size(); n++ )
	{
		SMetadataDecl *decl = &foundDeclarations[n];
		module->SetDefaultNamespace(decl->nameSpace.c_str());
		if( decl->type == MDT_TYPE )
		{
			// Find the type id
			int typeId = module->GetTypeIdByDecl(decl->declaration.c_str());
			assert( typeId >= 0 );
			if( typeId >= 0 )
				typeMetadataMap.insert(map<int, vector<string> >::value_type(typeId, decl->metadata));
		}
		else if( decl->type == MDT_FUNC )
		{
			if( decl->parentClass == "" )
			{
				// Find the function id
				asIScriptFunction *func = module->GetFunctionByDecl(decl->declaration.c_str());
				assert( func );
				if( func )
					funcMetadataMap.insert(map<int, vector<string> >::value_type(func->GetId(), decl->metadata));
			}
			else
			{
				// Find the method id
				int typeId = module->GetTypeIdByDecl(decl->parentClass.c_str());
				assert( typeId > 0 );
				map<int, SClassMetadata>::iterator it = classMetadataMap.find(typeId);
				if( it == classMetadataMap.end() )
				{
					classMetadataMap.insert(map<int, SClassMetadata>::value_type(typeId, SClassMetadata(decl->parentClass)));
					it = classMetadataMap.find(typeId);
				}

				asITypeInfo *type = engine->GetTypeInfoById(typeId);
				asIScriptFunction *func = type->GetMethodByDecl(decl->declaration.c_str());
				assert( func );
				if( func )
					it->second.funcMetadataMap.insert(map<int, vector<string> >::value_type(func->GetId(), decl->metadata));
			}
		}
		else if( decl->type == MDT_VIRTPROP )
		{
			if( decl->parentClass == "" )
			{
				// Find the global virtual property accessors
				asIScriptFunction *func = module->GetFunctionByName(("get_" + decl->declaration).c_str());
				if( func )
					funcMetadataMap.insert(map<int, vector<string> >::value_type(func->GetId(), decl->metadata));
				func = module->GetFunctionByName(("set_" + decl->declaration).c_str());
				if( func )
					funcMetadataMap.insert(map<int, vector<string> >::value_type(func->GetId(), decl->metadata));
			}
			else
			{
				// Find the method virtual property accessors
				int typeId = module->GetTypeIdByDecl(decl->parentClass.c_str());
				assert( typeId > 0 );
				map<int, SClassMetadata>::iterator it = classMetadataMap.find(typeId);
				if( it == classMetadataMap.end() )
				{
					classMetadataMap.insert(map<int, SClassMetadata>::value_type(typeId, SClassMetadata(decl->parentClass)));
					it = classMetadataMap.find(typeId);
				}

				asITypeInfo *type = engine->GetTypeInfoById(typeId);
				asIScriptFunction *func = type->GetMethodByName(("get_" + decl->declaration).c_str());
				if( func )
					it->second.funcMetadataMap.insert(map<int, vector<string> >::value_type(func->GetId(), decl->metadata));
				func = type->GetMethodByName(("set_" + decl->declaration).c_str());
				if( func )
					it->second.funcMetadataMap.insert(map<int, vector<string> >::value_type(func->GetId(), decl->metadata));
			}
		}
		else if( decl->type == MDT_VAR )
		{
			if( decl->parentClass == "" )
			{
				// Find the global variable index
				int varIdx = module->GetGlobalVarIndexByName(decl->declaration.c_str());
				assert( varIdx >= 0 );
				if( varIdx >= 0 )
					varMetadataMap.insert(map<int, vector<string> >::value_type(varIdx, decl->metadata));
			}
			else
			{
				int typeId = module->GetTypeIdByDecl(decl->parentClass.c_str());
				assert( typeId > 0 );

				// Add the classes if needed
				map<int, SClassMetadata>::iterator it = classMetadataMap.find(typeId);
				if( it == classMetadataMap.end() )
				{
					classMetadataMap.insert(map<int, SClassMetadata>::value_type(typeId, SClassMetadata(decl->parentClass)));
					it = classMetadataMap.find(typeId);
				}

				// Add the variable to class
				asITypeInfo *objectType = engine->GetTypeInfoById(typeId);
				int idx = -1;

				// Search through all properties to get proper declaration
				for( asUINT i = 0; i < (asUINT)objectType->GetPropertyCount(); ++i )
				{
					const char *name;
					objectType->GetProperty(i, &name);
					if( decl->declaration == name )
					{
						idx = i;
						break;
					}
				}

				// If found, add it
				assert( idx >= 0 );
				if( idx >= 0 ) it->second.varMetadataMap.insert(map<int, vector<string> >::value_type(idx, decl->metadata));
			}
		}
		else if (decl->type == MDT_FUNC_OR_VAR)
		{
			if (decl->parentClass == "")
			{
				// Find the global variable index
				int varIdx = module->GetGlobalVarIndexByName(decl->name.c_str());
				if (varIdx >= 0)
					varMetadataMap.insert(map<int, vector<string> >::value_type(varIdx, decl->metadata));
				else
				{
					asIScriptFunction *func = module->GetFunctionByDecl(decl->declaration.c_str());
					assert(func);
					if (func)
						funcMetadataMap.insert(map<int, vector<string> >::value_type(func->GetId(), decl->metadata));
				}
			}
			else
			{
				int typeId = module->GetTypeIdByDecl(decl->parentClass.c_str());
				assert(typeId > 0);

				// Add the classes if needed
				map<int, SClassMetadata>::iterator it = classMetadataMap.find(typeId);
				if (it == classMetadataMap.end())
				{
					classMetadataMap.insert(map<int, SClassMetadata>::value_type(typeId, SClassMetadata(decl->parentClass)));
					it = classMetadataMap.find(typeId);
				}

				// Add the variable to class
				asITypeInfo *objectType = engine->GetTypeInfoById(typeId);
				int idx = -1;

				// Search through all properties to get proper declaration
				for (asUINT i = 0; i < (asUINT)objectType->GetPropertyCount(); ++i)
				{
					const char *name;
					objectType->GetProperty(i, &name);
					if (decl->name == name)
					{
						idx = i;
						break;
					}
				}

				// If found, add it
				if (idx >= 0) 
					it->second.varMetadataMap.insert(map<int, vector<string> >::value_type(idx, decl->metadata));
				else
				{
					// Look for the matching method instead
					asITypeInfo *type = engine->GetTypeInfoById(typeId);
					asIScriptFunction *func = type->GetMethodByDecl(decl->declaration.c_str());
					if (func)
						it->second.funcMetadataMap.insert(map<int, vector<string> >::value_type(func->GetId(), decl->metadata));
				}
			}
		}
	}
	module->SetDefaultNamespace("");
#endif

	return 0;
}

int CScriptBuilder::SkipStatement(int pos)
{
	asUINT len = 0;

	// Skip until ; or { whichever comes first
	while( pos < (int)modifiedScript.length() && modifiedScript[pos] != ';' && modifiedScript[pos] != '{' )
	{
		engine->ParseToken(&modifiedScript[pos], modifiedScript.size() - pos, &len);
		pos += len;
	}

	// Skip entire statement block
	if( pos < (int)modifiedScript.length() && modifiedScript[pos] == '{' )
	{
		pos += 1;

		// Find the end of the statement block
		int level = 1;
		while( level > 0 && pos < (int)modifiedScript.size() )
		{
			asETokenClass t = engine->ParseToken(&modifiedScript[pos], modifiedScript.size() - pos, &len);
			if( t == asTC_KEYWORD )
			{
				if( modifiedScript[pos] == '{' )
					level++;
				else if( modifiedScript[pos] == '}' )
					level--;
			}

			pos += len;
		}
	}
	else
		pos += 1;

	return pos;
}

// Overwrite all code with blanks until the matching #endif
int CScriptBuilder::ExcludeCode(int pos)
{
	asUINT len = 0;
	int nested = 0;
	while( pos < (int)modifiedScript.size() )
	{
		engine->ParseToken(&modifiedScript[pos], modifiedScript.size() - pos, &len);
		if( modifiedScript[pos] == '#' )
		{
			modifiedScript[pos] = ' ';
			pos++;

			// Is it an #if or #endif directive?
			engine->ParseToken(&modifiedScript[pos], modifiedScript.size() - pos, &len);
			string token;
			token.assign(&modifiedScript[pos], len);
			OverwriteCode(pos, len);

			if( token == "if" || token == "ifndef" || token == "ifdef" )
			{
				nested++;
			}
			else if( token == "endif" )
			{
				if( nested-- == 0 )
				{
					pos += len;
					break;
				}
			}
		}
		else if( modifiedScript[pos] != '\n' )
		{
			OverwriteCode(pos, len);
		}
		pos += len;
	}

	return pos;
}

// Overwrite all characters except line breaks with blanks
void CScriptBuilder::OverwriteCode(int start, int len)
{
	char *code = &modifiedScript[start];
	for( int n = 0; n < len; n++ )
	{
		if( *code != '\n' )
			*code = ' ';
		code++;
	}
}

#if AS_PROCESS_METADATA == 1
int CScriptBuilder::ExtractMetadata(int pos, vector<string> &metadata)
{
	metadata.clear();

	// Extract all metadata. They can be separated by whitespace and comments
	for (;;)
	{
		string metadataString = "";

		// Overwrite the metadata with space characters to allow compilation
		modifiedScript[pos] = ' ';

		// Skip opening brackets
		pos += 1;

		int level = 1;
		asUINT len = 0;
		while (level > 0 && pos < (int)modifiedScript.size())
		{
			asETokenClass t = engine->ParseToken(&modifiedScript[pos], modifiedScript.size() - pos, &len);
			if (t == asTC_KEYWORD)
			{
				if (modifiedScript[pos] == '[')
					level++;
				else if (modifiedScript[pos] == ']')
					level--;
			}

			// Copy the metadata to our buffer
			if (level > 0)
				metadataString.append(&modifiedScript[pos], len);

			// Overwrite the metadata with space characters to allow compilation
			if (t != asTC_WHITESPACE)
				OverwriteCode(pos, len);

			pos += len;
		}

		metadata.push_back(metadataString);

		// Check for more metadata. Possibly separated by comments
		asETokenClass t = engine->ParseToken(&modifiedScript[pos], modifiedScript.size() - pos, &len);
		while (t == asTC_COMMENT || t == asTC_WHITESPACE)
		{
			pos += len;
			t = engine->ParseToken(&modifiedScript[pos], modifiedScript.size() - pos, &len);
		}

		if (modifiedScript[pos] != '[')
			break;
	}

	return pos;
}

int CScriptBuilder::ExtractDeclaration(int pos, string &name, string &declaration, int &type)
{
	declaration = "";
	type = 0;

	int start = pos;

	std::string token;
	asUINT len = 0;
	asETokenClass t = asTC_WHITESPACE;

	// Skip white spaces, comments, and leading decorators
	do
	{
		pos += len;
		t = engine->ParseToken(&modifiedScript[pos], modifiedScript.size() - pos, &len);
		token.assign(&modifiedScript[pos], len);
	} while ( t == asTC_WHITESPACE || t == asTC_COMMENT || 
	          token == "private" || token == "protected" || 
	          token == "shared" || token == "external" || 
	          token == "final" || token == "abstract" );

	// We're expecting, either a class, interface, function, or variable declaration
	if( t == asTC_KEYWORD || t == asTC_IDENTIFIER )
	{
		token.assign(&modifiedScript[pos], len);
		if( token == "interface" || token == "class" || token == "enum" )
		{
			// Skip white spaces and comments
			do
			{
				pos += len;
				t = engine->ParseToken(&modifiedScript[pos], modifiedScript.size() - pos, &len);
			} while ( t == asTC_WHITESPACE || t == asTC_COMMENT );

			if( t == asTC_IDENTIFIER )
			{
				type = MDT_TYPE;
				declaration.assign(&modifiedScript[pos], len);
				pos += len;
				return pos;
			}
		}
		else
		{
			// For function declarations, store everything up to the start of the 
			// statement block, except for succeeding decorators (final, override, etc)

			// For variable declaration store just the name as there can only be one

			// We'll only know if the declaration is a variable or function declaration
			// when we see the statement block, or absense of a statement block.
			bool hasParenthesis = false;
			int nestedParenthesis = 0;
			declaration.append(&modifiedScript[pos], len);
			pos += len;
			for(; pos < (int)modifiedScript.size();)
			{
				t = engine->ParseToken(&modifiedScript[pos], modifiedScript.size() - pos, &len);
				token.assign(&modifiedScript[pos], len);
				if (t == asTC_KEYWORD)
				{
					if (token == "{" && nestedParenthesis == 0)
					{
						if (hasParenthesis)
						{
							// We've found the end of a function signature
							type = MDT_FUNC;
						}
						else
						{
							// We've found a virtual property. Just keep the name
							declaration = name;
							type = MDT_VIRTPROP;
						}
						return pos;
					}
					if ((token == "=" && !hasParenthesis) || token == ";")
					{
						if (hasParenthesis)
						{
							// The declaration is ambigous. It can be a variable with initialization, or a function prototype
							type = MDT_FUNC_OR_VAR;
						}
						else
						{
							// Substitute the declaration with just the name
							declaration = name;
							type = MDT_VAR;
						}
						return pos;
					}
					else if (token == "(")
					{
						nestedParenthesis++;

						// This is the first parenthesis we encounter. If the parenthesis isn't followed
						// by a statement block, then this is a variable declaration, in which case we
						// should only store the type and name of the variable, not the initialization parameters.
						hasParenthesis = true;
					}
					else if (token == ")")
					{
						nestedParenthesis--;
					}
				}
				else if( t == asTC_IDENTIFIER )
				{
					// If a parenthesis is already found then the name is already known so it must not be overwritten
					if( !hasParenthesis )
						name = token;
				}

				// Skip trailing decorators
				if( !hasParenthesis || nestedParenthesis > 0 || t != asTC_IDENTIFIER || (token != "final" && token != "override" && token != "delete" && token != "property"))
					declaration += token;

				pos += len;
			}
		}
	}

	return start;
}

vector<string> CScriptBuilder::GetMetadataForType(int typeId)
{
	map<int,vector<string> >::iterator it = typeMetadataMap.find(typeId);
	if( it != typeMetadataMap.end() )
		return it->second;

	return vector<string>();
}

vector<string> CScriptBuilder::GetMetadataForFunc(asIScriptFunction *func)
{
	if( func )
	{
		map<int,vector<string> >::iterator it = funcMetadataMap.find(func->GetId());
		if( it != funcMetadataMap.end() )
			return it->second;
	}

	return vector<string>();
}

vector<string> CScriptBuilder::GetMetadataForVar(int varIdx)
{
	map<int,vector<string> >::iterator it = varMetadataMap.find(varIdx);
	if( it != varMetadataMap.end() )
		return it->second;

	return vector<string>();
}

vector<string> CScriptBuilder::GetMetadataForTypeProperty(int typeId, int varIdx)
{
	map<int, SClassMetadata>::iterator typeIt = classMetadataMap.find(typeId);
	if(typeIt == classMetadataMap.end()) return vector<string>();

	map<int, vector<string> >::iterator propIt = typeIt->second.varMetadataMap.find(varIdx);
	if(propIt == typeIt->second.varMetadataMap.end()) return vector<string>();

	return propIt->second;
}

vector<string> CScriptBuilder::GetMetadataForTypeMethod(int typeId, asIScriptFunction *method)
{
	if( method )
	{
		map<int, SClassMetadata>::iterator typeIt = classMetadataMap.find(typeId);
		if (typeIt == classMetadataMap.end()) return vector<string>();

		map<int, vector<string> >::iterator methodIt = typeIt->second.funcMetadataMap.find(method->GetId());
		if(methodIt == typeIt->second.funcMetadataMap.end()) return vector<string>();

		return methodIt->second;
	}

	return vector<string>();
}
#endif

string GetAbsolutePath(const string &file)
{
	string str = file;

	// If this is a relative path, complement it with the current path
	if( !((str.length() > 0 && (str[0] == '/' || str[0] == '\\')) ||
		  str.find(":") != string::npos) )
	{
		str = GetCurrentDir() + "/" + str;
	}

	// Replace backslashes for forward slashes
	size_t pos = 0;
	while( (pos = str.find("\\", pos)) != string::npos )
		str[pos] = '/';

	// Replace /./ with /
	pos = 0;
	while( (pos = str.find("/./", pos)) != string::npos )
		str.erase(pos+1, 2);

	// For each /../ remove the parent dir and the /../
	pos = 0;
	while( (pos = str.find("/../")) != string::npos )
	{
		size_t pos2 = str.rfind("/", pos-1);
		if( pos2 != string::npos )
			str.erase(pos2, pos+3-pos2);
		else
		{
			// The path is invalid
			break;
		}
	}

	return str;
}

string GetCurrentDir()
{
	char buffer[1024];
#if defined(_MSC_VER) || defined(_WIN32)
	#ifdef _WIN32_WCE
	static TCHAR apppath[MAX_PATH] = TEXT("");
	if (!apppath[0])
	{
		GetModuleFileName(NULL, apppath, MAX_PATH);

		int appLen = _tcslen(apppath);

		// Look for the last backslash in the path, which would be the end
		// of the path itself and the start of the filename.  We only want
		// the path part of the exe's full-path filename
		// Safety is that we make sure not to walk off the front of the
		// array (in case the path is nothing more than a filename)
		while (appLen > 1)
		{
			if (apppath[appLen-1] == TEXT('\\'))
				break;
			appLen--;
		}

		// Terminate the string after the trailing backslash
		apppath[appLen] = TEXT('\0');
	}
		#ifdef _UNICODE
	wcstombs(buffer, apppath, min(1024, wcslen(apppath)*sizeof(wchar_t)));
		#else
	memcpy(buffer, apppath, min(1024, strlen(apppath)));
		#endif

	return buffer;
	#elif defined(__S3E__)
	// Marmalade uses its own portable C library
	return getcwd(buffer, (int)1024);
	#elif _XBOX_VER >= 200
	// XBox 360 doesn't support the getcwd function, just use the root folder
	return "game:/";
	#elif defined(_M_ARM)
	// TODO: How to determine current working dir on Windows Phone?
	return "";
	#elif defined(_MSC_VER)
	return _getcwd(buffer, (int)1024);
	#else
	std::string filename;
    #if defined(__argc) && defined(__argv)
    	if (__argc) filename = std::string(__argv[0]);
    #endif

	if (!filename.length())
	{
		char path[MAX_PATH] = { 0 };
		GetModuleFileNameA(NULL, path, MAX_PATH);
		filename = std::string(path);
	}
	const size_t last_slash_idx = filename.rfind('\\');
	if (std::string::npos != last_slash_idx) filename = filename.substr(0, last_slash_idx);
	return filename;
	#endif // _MSC_VER
#elif defined(__APPLE__) || defined(__linux__)
	return getcwd(buffer, 1024);
#else
	return "";
#endif
}

//---------------------------------------------------------------------------------------------------------------------
// Preprocessor
//
// Runs over a script section before anything else looks at it. Directives are lines whose first token is '#'; a line
// ending with a backslash continues on the next one.
//
//   #if expr, #elif expr        conditional compilation on an expression, see EvaluateCondition
//   #ifdef W, #ifndef W         whether a word is defined
//   #elifdef W, #elifndef W     the same, as the next branch of a conditional
//   #else, #endif
//   #define W                   defines a word, true in conditions
//   #define W value             a word replaced by its value wherever it's used
//   #define F(a, b) value       a macro taking arguments; #a in the value is the argument a as a string
//   #undef W
//   #error text, #warning text  reports text; #error fails the build
//
// __LINE__ and __FILE__ are replaced by the line number and the section's name. #include and #pragma are left for the
// pass that follows. Excluded code and directives are replaced by blanks, keeping every line break where it was, so
// the compiler's line numbers still match the file.
//---------------------------------------------------------------------------------------------------------------------

namespace
{
string BlankOut(const string &code)
{
	string blank(code);
	for( size_t n = 0; n < blank.size(); n++ )
		if( blank[n] != '\n' )
			blank[n] = ' ';
	return blank;
}

int CountLineBreaks(const string &text, size_t start = 0, size_t end = string::npos)
{
	if( end > text.size() )
		end = text.size();
	int count = 0;
	for( size_t n = start; n < end; n++ )
		if( text[n] == '\n' )
			count++;
	return count;
}

string Trim(const string &text)
{
	size_t start = text.find_first_not_of(" \t\r\n");
	if( start == string::npos )
		return "";
	size_t end = text.find_last_not_of(" \t\r\n");
	return text.substr(start, end - start + 1);
}

bool IsIdentifierStart(char c)
{
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

bool IsIdentifierChar(char c)
{
	return IsIdentifierStart(c) || (c >= '0' && c <= '9');
}

// Reads an identifier at pos, skipping blanks before it; empty if there's none
string ReadIdentifier(const string &text, size_t &pos)
{
	while( pos < text.size() && (text[pos] == ' ' || text[pos] == '\t') )
		pos++;
	size_t start = pos;
	if( pos < text.size() && IsIdentifierStart(text[pos]) )
		while( pos < text.size() && IsIdentifierChar(text[pos]) )
			pos++;
	return text.substr(start, pos - start);
}

string Quote(const string &text)
{
	string quoted = "\"";
	for( size_t n = 0; n < text.size(); n++ )
	{
		if( text[n] == '"' || text[n] == '\\' )
			quoted += '\\';
		quoted += text[n];
	}
	return quoted + "\"";
}

string ToString(asINT64 value)
{
	char buffer[32];
	snprintf(buffer, sizeof(buffer), "%lld", (long long)value);
	return buffer;
}

struct SToken
{
	asETokenClass type;
	string        text;
};

// The tokens of a piece of code, without whitespace and comments
vector<SToken> Tokenize(asIScriptEngine *engine, const string &code)
{
	vector<SToken> tokens;
	size_t pos = 0;
	while( pos < code.size() )
	{
		asUINT len = 0;
		asETokenClass type = engine->ParseToken(&code[pos], code.size() - pos, &len);
		if( len == 0 )
			len = 1;
		if( type != asTC_WHITESPACE && type != asTC_COMMENT )
		{
			SToken token;
			token.type = type;
			token.text = code.substr(pos, len);
			tokens.push_back(token);
		}
		pos += len;
	}
	return tokens;
}

// A directive's text without its comments, its whitespace collapsed
string StripComments(asIScriptEngine *engine, const string &text)
{
	string result;
	size_t pos = 0;
	bool space = false;
	while( pos < text.size() )
	{
		asUINT len = 0;
		asETokenClass type = engine->ParseToken(&text[pos], text.size() - pos, &len);
		if( len == 0 )
			len = 1;
		if( type == asTC_WHITESPACE || type == asTC_COMMENT )
			space = true;
		else
		{
			if( space && !result.empty() )
				result += ' ';
			space = false;
			result.append(text, pos, len);
		}
		pos += len;
	}
	return result;
}

// Evaluates #if expressions: a recursive descent parser over the expression's tokens, with C's operators and
// precedence, AngelScript's and, or, xor, not and ^^, and strings, which can only be compared with == and !=
class CConditionParser
{
public:
	CConditionParser(const vector<SToken> &tokens) : tokens(tokens), pos(0) {}

	bool Parse(asINT64 &result, string &error)
	{
		SValue value;
		if( !Conditional(value) || !RequireNumber(value) )
		{
			error = this->error;
			return false;
		}
		if( pos < tokens.size() )
		{
			error = "Unexpected '" + tokens[pos].text + "' in the condition";
			return false;
		}
		result = value.number;
		return true;
	}

private:
	struct SValue
	{
		SValue() : isString(false), number(0) {}
		bool    isString;
		asINT64 number;
		string  text;
	};

	const vector<SToken> &tokens;
	size_t                pos;
	string                error;

	bool Peek(const char *a, const char *b = 0) const
	{
		return pos < tokens.size() && (tokens[pos].text == a || (b && tokens[pos].text == b));
	}

	bool Fail(const string &message)
	{
		if( error.empty() )
			error = message;
		return false;
	}

	bool RequireNumber(const SValue &value)
	{
		return value.isString ? Fail("A string can only be compared with == or != in a condition") : true;
	}

	static SValue Number(asINT64 number)
	{
		SValue value;
		value.number = number;
		return value;
	}

	bool Conditional(SValue &result)
	{
		if( !LogicalOr(result) )
			return false;
		if( !Peek("?") )
			return true;
		pos++;
		SValue whenTrue, whenFalse;
		if( !RequireNumber(result) || !Conditional(whenTrue) )
			return false;
		if( !Peek(":") )
			return Fail("Expected ':' in the condition");
		pos++;
		if( !Conditional(whenFalse) )
			return false;
		result = result.number ? whenTrue : whenFalse;
		return true;
	}

	bool LogicalOr(SValue &result)
	{
		if( !LogicalXor(result) )
			return false;
		while( Peek("||", "or") )
		{
			pos++;
			SValue right;
			if( !RequireNumber(result) || !LogicalXor(right) || !RequireNumber(right) )
				return false;
			result = Number((result.number || right.number) ? 1 : 0);
		}
		return true;
	}

	bool LogicalXor(SValue &result)
	{
		if( !LogicalAnd(result) )
			return false;
		while( Peek("^^", "xor") )
		{
			pos++;
			SValue right;
			if( !RequireNumber(result) || !LogicalAnd(right) || !RequireNumber(right) )
				return false;
			result = Number(((result.number != 0) != (right.number != 0)) ? 1 : 0);
		}
		return true;
	}

	bool LogicalAnd(SValue &result)
	{
		if( !BitOr(result) )
			return false;
		while( Peek("&&", "and") )
		{
			pos++;
			SValue right;
			if( !RequireNumber(result) || !BitOr(right) || !RequireNumber(right) )
				return false;
			result = Number((result.number && right.number) ? 1 : 0);
		}
		return true;
	}

	bool BitOr(SValue &result)
	{
		if( !BitXor(result) )
			return false;
		while( Peek("|") )
		{
			pos++;
			SValue right;
			if( !RequireNumber(result) || !BitXor(right) || !RequireNumber(right) )
				return false;
			result = Number(result.number | right.number);
		}
		return true;
	}

	bool BitXor(SValue &result)
	{
		if( !BitAnd(result) )
			return false;
		while( Peek("^") )
		{
			pos++;
			SValue right;
			if( !RequireNumber(result) || !BitAnd(right) || !RequireNumber(right) )
				return false;
			result = Number(result.number ^ right.number);
		}
		return true;
	}

	bool BitAnd(SValue &result)
	{
		if( !Equality(result) )
			return false;
		while( Peek("&") )
		{
			pos++;
			SValue right;
			if( !RequireNumber(result) || !Equality(right) || !RequireNumber(right) )
				return false;
			result = Number(result.number & right.number);
		}
		return true;
	}

	bool Equality(SValue &result)
	{
		if( !Relational(result) )
			return false;
		while( Peek("==", "!=") )
		{
			bool equal = tokens[pos++].text == "==";
			SValue right;
			if( !Relational(right) )
				return false;
			if( result.isString != right.isString )
				return Fail("A string can only be compared with another string");
			bool same = result.isString ? result.text == right.text : result.number == right.number;
			result = Number(same == equal ? 1 : 0);
		}
		return true;
	}

	bool Relational(SValue &result)
	{
		if( !Shift(result) )
			return false;
		while( Peek("<", "<=") || Peek(">", ">=") )
		{
			string op = tokens[pos++].text;
			SValue right;
			if( !RequireNumber(result) || !Shift(right) || !RequireNumber(right) )
				return false;
			bool value = op == "<" ? result.number < right.number : op == "<=" ? result.number <= right.number : op == ">" ? result.number > right.number : result.number >= right.number;
			result = Number(value ? 1 : 0);
		}
		return true;
	}

	bool Shift(SValue &result)
	{
		if( !Additive(result) )
			return false;
		while( Peek("<<", ">>") )
		{
			bool left = tokens[pos++].text == "<<";
			SValue right;
			if( !RequireNumber(result) || !Additive(right) || !RequireNumber(right) )
				return false;
			if( right.number < 0 || right.number > 63 )
				return Fail("Shift by a negative number or by more than 63 bits in the condition");
			result = Number(left ? (asINT64)((asQWORD)result.number << right.number) : result.number >> right.number);
		}
		return true;
	}

	bool Additive(SValue &result)
	{
		if( !Multiplicative(result) )
			return false;
		while( Peek("+", "-") )
		{
			bool add = tokens[pos++].text == "+";
			SValue right;
			if( !RequireNumber(result) || !Multiplicative(right) || !RequireNumber(right) )
				return false;
			result = Number(add ? result.number + right.number : result.number - right.number);
		}
		return true;
	}

	bool Multiplicative(SValue &result)
	{
		if( !Unary(result) )
			return false;
		while( Peek("*", "/") || Peek("%") )
		{
			string op = tokens[pos++].text;
			SValue right;
			if( !RequireNumber(result) || !Unary(right) || !RequireNumber(right) )
				return false;
			if( op != "*" && right.number == 0 )
				return Fail("Division by zero in the condition");
			result = Number(op == "*" ? result.number * right.number : op == "/" ? result.number / right.number : result.number % right.number);
		}
		return true;
	}

	bool Unary(SValue &result)
	{
		if( Peek("!", "not") || Peek("~") || Peek("-", "+") )
		{
			string op = tokens[pos++].text;
			if( !Unary(result) || !RequireNumber(result) )
				return false;
			if( op == "!" || op == "not" )
				result = Number(result.number ? 0 : 1);
			else if( op == "~" )
				result = Number(~result.number);
			else if( op == "-" )
				result = Number(-result.number);
			return true;
		}
		return Primary(result);
	}

	bool Primary(SValue &result)
	{
		if( pos >= tokens.size() )
			return Fail("The condition ends too soon");
		const SToken &token = tokens[pos++];
		if( token.text == "(" )
		{
			if( !Conditional(result) )
				return false;
			if( !Peek(")") )
				return Fail("Expected ')' in the condition");
			pos++;
			return true;
		}
		if( token.text == "true" || token.text == "false" )
		{
			result = Number(token.text == "true" ? 1 : 0);
			return true;
		}
		if( token.type == asTC_VALUE && (token.text[0] == '"' || token.text[0] == '\'') )
		{
			// Strings, including heredoc strings
			size_t quotes = token.text.compare(0, 3, "\"\"\"") == 0 ? 3 : 1;
			string text = token.text.substr(quotes, token.text.size() - 2 * quotes);
			result.isString = true;
			result.text.clear();
			for( size_t n = 0; n < text.size(); n++ )
			{
				if( text[n] == '\\' && quotes == 1 && n + 1 < text.size() )
				{
					char c = text[++n];
					result.text += c == 'n' ? '\n' : c == 't' ? '\t' : c;
				}
				else
					result.text += text[n];
			}
			return true;
		}
		if( token.type == asTC_VALUE )
			return ParseNumber(token.text, result);
		return Fail("Unexpected '" + token.text + "' in the condition");
	}

	bool ParseNumber(const string &text, SValue &result)
	{
		// Digit separators, as in 1'000'000
		string digits;
		for( size_t n = 0; n < text.size(); n++ )
			if( text[n] != '\'' )
				digits += text[n];
		int base = 10;
		size_t start = 0;
		if( digits.size() > 2 && digits[0] == '0' )
		{
			char prefix = (char)tolower(digits[1]);
			if( prefix == 'x' ) base = 16;
			else if( prefix == 'b' ) base = 2;
			else if( prefix == 'o' ) base = 8;
			else if( prefix == 'd' ) base = 10;
			if( prefix == 'x' || prefix == 'b' || prefix == 'o' || prefix == 'd' )
				start = 2;
		}
		const char *begin = digits.c_str() + start;
		char *end = 0;
		asQWORD value = strtoull(begin, &end, base);
		if( end == begin || *end != '\0' )
			return Fail("'" + text + "' isn't a whole number; conditions only use whole numbers");
		result = Number((asINT64)value);
		return true;
	}
};
} // namespace

int CScriptBuilder::LineOfPosition(unsigned int pos) const
{
	return CountLineBreaks(modifiedScript, 0, pos) + 1;
}

void CScriptBuilder::PreprocessorMessage(const char *sectionname, int line, asEMsgType type, const string &message)
{
	engine->WriteMessage(sectionname, line, 1, type, message.c_str());
}

int CScriptBuilder::Preprocess(const char *sectionname, int lineOffset)
{
	string out;
	out.reserve(modifiedScript.size());
	vector<SCondition> conditions;
	set<string> expanding;
	int errors = 0;

	int line = 1;
	unsigned int pos = 0;
	unsigned int chunkStart = 0;
	int chunkLine = 1;
	bool atLineStart = true;

	while( true )
	{
		bool atEnd = pos >= modifiedScript.size();
		bool directive = !atEnd && atLineStart && modifiedScript[pos] == '#';

		if( atEnd || directive )
		{
			// The code since the last directive: expanded if it's compiled, blanked out if it isn't
			string chunk = modifiedScript.substr(chunkStart, pos - chunkStart);
			bool active = conditions.empty() || conditions.back().active;
			out += active ? ExpandMacros(chunk, sectionname, chunkLine + lineOffset, expanding, errors) : BlankOut(chunk);
		}
		if( atEnd )
			break;

		if( directive )
		{
			// The directive runs to the end of the line, and on to the next lines while they end with a backslash
			unsigned int end = pos;
			string text;
			int continued = 0;
			while( true )
			{
				size_t lineEnd = modifiedScript.find('\n', end);
				if( lineEnd == string::npos )
					lineEnd = modifiedScript.size();
				string segment = modifiedScript.substr(end, lineEnd - end);
				if( !segment.empty() && segment[segment.size() - 1] == '\r' )
					segment.erase(segment.size() - 1);
				if( !segment.empty() && segment[segment.size() - 1] == '\\' && lineEnd < modifiedScript.size() )
				{
					text += segment.substr(0, segment.size() - 1) + " ";
					end = (unsigned int)lineEnd + 1;
					continued++;
					continue;
				}
				text += segment;
				end = (unsigned int)lineEnd;
				break;
			}

			size_t namePos = 1;
			string name = ReadIdentifier(text, namePos);
			bool active = conditions.empty() || conditions.back().active;
			bool passOn = name == "include" || name == "pragma" || (text.size() > 1 && text[1] == '!');
			if( passOn )
			{
				// #include, #pragma and #! lines are for the next pass, which only sees the compiled ones
				string original = modifiedScript.substr(pos, end - pos);
				out += active ? original : BlankOut(original);
			}
			else
			{
				if( PreprocessDirective(text.substr(1), sectionname, line + lineOffset, conditions) < 0 )
					errors++;
				out += BlankOut(modifiedScript.substr(pos, end - pos));
			}

			line += continued;
			pos = end;
			chunkStart = pos;
			chunkLine = line;
			atLineStart = false;
			continue;
		}

		asUINT len = 0;
		asETokenClass type = engine->ParseToken(&modifiedScript[pos], modifiedScript.size() - pos, &len);
		if( len == 0 )
			len = 1;
		int breaks = CountLineBreaks(modifiedScript, pos, pos + len);
		line += breaks;
		// Comments count as whitespace, as they do in C: a directive can follow one on its line
		if( type == asTC_WHITESPACE || type == asTC_COMMENT )
		{
			if( breaks > 0 )
				atLineStart = true;
		}
		else
			atLineStart = false;
		pos += len;
	}

	for( size_t n = 0; n < conditions.size(); n++ )
	{
		char buffer[64];
		snprintf(buffer, sizeof(buffer), "#if on line %d has no #endif", conditions[n].line);
		PreprocessorMessage(sectionname, conditions[n].line, asMSGTYPE_ERROR, buffer);
		errors++;
	}

	modifiedScript = out;
	return errors > 0 ? -1 : 0;
}

int CScriptBuilder::PreprocessDirective(const string &directive, const char *sectionname, int line, vector<SCondition> &conditions)
{
	size_t pos = 0;
	string name = ReadIdentifier(directive, pos);
	string rest = directive.substr(pos);
	bool active = conditions.empty() || conditions.back().active;

	// Conditionals are followed even in excluded code, to find where the exclusion ends
	if( name == "if" || name == "ifdef" || name == "ifndef" )
	{
		SCondition condition;
		condition.line = line;
		condition.parentActive = active;
		condition.seenElse = false;
		bool result = false;
		int r = 0;
		if( active )
		{
			if( name == "if" )
			{
				if( !EvaluateCondition(StripComments(engine, rest), sectionname, line, result) )
					r = -1;
			}
			else
			{
				size_t wordPos = 0;
				string word = ReadIdentifier(rest, wordPos);
				if( word.empty() || !Trim(StripComments(engine, rest.substr(wordPos))).empty() )
				{
					PreprocessorMessage(sectionname, line, asMSGTYPE_ERROR, "#" + name + " takes one word");
					r = -1;
				}
				result = IsWordDefined(word.c_str()) == (name == "ifdef");
			}
		}
		condition.active = active && result;
		condition.taken = condition.active;
		conditions.push_back(condition);
		return r;
	}
	if( name == "elif" || name == "elifdef" || name == "elifndef" )
	{
		if( conditions.empty() )
		{
			PreprocessorMessage(sectionname, line, asMSGTYPE_ERROR, "#" + name + " without #if");
			return -1;
		}
		SCondition &condition = conditions.back();
		if( condition.seenElse )
		{
			PreprocessorMessage(sectionname, line, asMSGTYPE_ERROR, "#" + name + " after #else");
			return -1;
		}
		condition.active = false;
		if( condition.parentActive && !condition.taken )
		{
			bool result = false;
			if( name == "elif" )
			{
				if( !EvaluateCondition(StripComments(engine, rest), sectionname, line, result) )
					return -1;
			}
			else
			{
				size_t wordPos = 0;
				string word = ReadIdentifier(rest, wordPos);
				if( word.empty() )
				{
					PreprocessorMessage(sectionname, line, asMSGTYPE_ERROR, "#" + name + " takes one word");
					return -1;
				}
				result = IsWordDefined(word.c_str()) == (name == "elifdef");
			}
			condition.active = result;
			condition.taken = result;
		}
		return 0;
	}
	if( name == "else" )
	{
		if( conditions.empty() )
		{
			PreprocessorMessage(sectionname, line, asMSGTYPE_ERROR, "#else without #if");
			return -1;
		}
		SCondition &condition = conditions.back();
		if( condition.seenElse )
		{
			PreprocessorMessage(sectionname, line, asMSGTYPE_ERROR, "A second #else for the same #if");
			return -1;
		}
		condition.seenElse = true;
		condition.active = condition.parentActive && !condition.taken;
		condition.taken = true;
		return 0;
	}
	if( name == "endif" )
	{
		if( conditions.empty() )
		{
			PreprocessorMessage(sectionname, line, asMSGTYPE_ERROR, "#endif without #if");
			return -1;
		}
		conditions.pop_back();
		return 0;
	}

	// The other directives only take effect in compiled code
	if( !active )
		return 0;

	if( name == "define" )
	{
		size_t wordPos = 0;
		string word = ReadIdentifier(rest, wordPos);
		if( word.empty() )
		{
			PreprocessorMessage(sectionname, line, asMSGTYPE_ERROR, "#define needs a word to define");
			return -1;
		}
		if( word == "defined" || word == "__LINE__" || word == "__FILE__" )
		{
			PreprocessorMessage(sectionname, line, asMSGTYPE_ERROR, "'" + word + "' can't be defined");
			return -1;
		}
		SMacro macro;
		// A parenthesis straight after the word starts the parameters; with a space before it, it's the value
		if( wordPos < rest.size() && rest[wordPos] == '(' )
		{
			macro.functionLike = true;
			size_t close = rest.find(')', wordPos);
			if( close == string::npos )
			{
				PreprocessorMessage(sectionname, line, asMSGTYPE_ERROR, "#define " + word + " has no ')' after its parameters");
				return -1;
			}
			string params = rest.substr(wordPos + 1, close - wordPos - 1);
			if( !Trim(params).empty() )
			{
				size_t start = 0;
				while( true )
				{
					size_t comma = params.find(',', start);
					string param = Trim(params.substr(start, comma == string::npos ? string::npos : comma - start));
					size_t check = 0;
					if( param.empty() || ReadIdentifier(param, check) != param )
					{
						PreprocessorMessage(sectionname, line, asMSGTYPE_ERROR, "#define " + word + " has an invalid parameter '" + param + "'");
						return -1;
					}
					for( size_t n = 0; n < macro.params.size(); n++ )
						if( macro.params[n] == param )
						{
							PreprocessorMessage(sectionname, line, asMSGTYPE_ERROR, "#define " + word + " has two parameters named '" + param + "'");
							return -1;
						}
					macro.params.push_back(param);
					if( comma == string::npos )
						break;
					start = comma + 1;
				}
			}
			wordPos = close + 1;
		}
		macro.value = Trim(StripComments(engine, rest.substr(wordPos)));

		map<string, SMacro>::iterator existing = definedWords.find(word);
		if( existing != definedWords.end() && (existing->second.value != macro.value || existing->second.functionLike != macro.functionLike || existing->second.params != macro.params) )
			PreprocessorMessage(sectionname, line, asMSGTYPE_WARNING, "Redefinition of " + word);
		definedWords[word] = macro;
		return 0;
	}
	if( name == "undef" )
	{
		size_t wordPos = 0;
		string word = ReadIdentifier(rest, wordPos);
		if( word.empty() )
		{
			PreprocessorMessage(sectionname, line, asMSGTYPE_ERROR, "Invalid value for #undef");
			return -1;
		}
		if( definedWords.erase(word) == 0 )
			PreprocessorMessage(sectionname, line, asMSGTYPE_WARNING, "Unable to undefine " + word + " it is not defined");
		return 0;
	}
	if( name == "error" || name == "warning" )
	{
		string message = Trim(rest);
		PreprocessorMessage(sectionname, line, name == "error" ? asMSGTYPE_ERROR : asMSGTYPE_WARNING, message.empty() ? "#" + name : message);
		return name == "error" ? -1 : 0;
	}
	if( name.empty() && Trim(StripComments(engine, rest)).empty() )
	{
		// A '#' on its own does nothing
		return 0;
	}
	PreprocessorMessage(sectionname, line, asMSGTYPE_ERROR, "Unknown preprocessor directive '#" + (name.empty() ? Trim(rest) : name) + "'");
	return -1;
}

string CScriptBuilder::ExpandMacros(const string &code, const char *sectionname, int line, set<string> &expanding, int &errors)
{
	string result;
	result.reserve(code.size());
	size_t pos = 0;
	while( pos < code.size() )
	{
		asUINT len = 0;
		asETokenClass type = engine->ParseToken(&code[pos], code.size() - pos, &len);
		if( len == 0 )
			len = 1;

		if( type == asTC_IDENTIFIER )
		{
			string word = code.substr(pos, len);
			map<string, SMacro>::const_iterator macro = definedWords.find(word);
			if( word == "__LINE__" )
			{
				result += ToString(line);
				pos += len;
				continue;
			}
			if( word == "__FILE__" )
			{
				result += Quote(sectionname);
				pos += len;
				continue;
			}
			// Words defined without a value are only for conditions, and are left as they are in code
			if( macro != definedWords.end() && expanding.find(word) == expanding.end() && (macro->second.functionLike || !macro->second.value.empty()) )
			{
				if( !macro->second.functionLike )
				{
					expanding.insert(word);
					result += ExpandMacros(macro->second.value, sectionname, line, expanding, errors);
					expanding.erase(word);
					pos += len;
					continue;
				}

				// A macro with parameters is only used when it's called
				size_t open = pos + len;
				while( open < code.size() )
				{
					asUINT skip = 0;
					asETokenClass skipType = engine->ParseToken(&code[open], code.size() - open, &skip);
					if( skipType != asTC_WHITESPACE && skipType != asTC_COMMENT )
						break;
					open += skip;
				}
				if( open < code.size() && code[open] == '(' )
				{
					// Collect the arguments, split at the commas outside of parentheses
					vector<string> args;
					string arg;
					int depth = 0;
					size_t p = open + 1;
					bool closed = false;
					while( p < code.size() )
					{
						asUINT argLen = 0;
						asETokenClass argType = engine->ParseToken(&code[p], code.size() - p, &argLen);
						if( argLen == 0 )
							argLen = 1;
						string token = code.substr(p, argLen);
						p += argLen;
						if( argType == asTC_KEYWORD && (token == "(" || token == "[" || token == "{") )
							depth++;
						else if( argType == asTC_KEYWORD && (token == ")" || token == "]" || token == "}") )
						{
							if( depth == 0 && token == ")" )
							{
								closed = true;
								break;
							}
							depth--;
						}
						else if( argType == asTC_KEYWORD && token == "," && depth == 0 )
						{
							args.push_back(Trim(arg));
							arg.clear();
							continue;
						}
						arg += token;
					}
					if( !closed )
					{
						PreprocessorMessage(sectionname, line, asMSGTYPE_ERROR, "The call to " + word + " has no ')'");
						errors++;
						result += code.substr(pos);
						break;
					}
					if( !(args.empty() && Trim(arg).empty() && macro->second.params.empty()) )
						args.push_back(Trim(arg));
					if( args.size() != macro->second.params.size() )
					{
						char buffer[128];
						snprintf(buffer, sizeof(buffer), "%s takes %d argument(s), but is given %d", word.c_str(), (int)macro->second.params.size(), (int)args.size());
						PreprocessorMessage(sectionname, line, asMSGTYPE_ERROR, buffer);
						errors++;
						result += code.substr(pos, p - pos);
						pos = p;
						continue;
					}

					// Put the arguments into the value: expanded where a parameter is used, as a string after #
					string body;
					const string &value = macro->second.value;
					size_t v = 0;
					while( v < value.size() )
					{
						asUINT valueLen = 0;
						asETokenClass valueType = engine->ParseToken(&value[v], value.size() - v, &valueLen);
						if( valueLen == 0 )
							valueLen = 1;
						string token = value.substr(v, valueLen);
						v += valueLen;
						if( token == "#" )
						{
							size_t namePos = v;
							string param = ReadIdentifier(value, namePos);
							size_t n = 0;
							for( ; n < macro->second.params.size() && macro->second.params[n] != param; n++ );
							if( !param.empty() && n < args.size() )
							{
								body += Quote(args[n]);
								v = namePos;
								continue;
							}
						}
						if( valueType == asTC_IDENTIFIER )
						{
							size_t n = 0;
							for( ; n < macro->second.params.size() && macro->second.params[n] != token; n++ );
							if( n < args.size() )
							{
								body += ExpandMacros(args[n], sectionname, line, expanding, errors);
								continue;
							}
						}
						body += token;
					}

					expanding.insert(word);
					result += ExpandMacros(body, sectionname, line, expanding, errors);
					expanding.erase(word);

					// The call may have taken several lines; the line breaks stay so the lines after it keep their numbers
					int breaks = CountLineBreaks(code, pos, p);
					result.append(breaks, '\n');
					line += breaks;
					pos = p;
					continue;
				}
			}
		}

		result.append(code, pos, len);
		line += CountLineBreaks(code, pos, pos + len);
		pos += len;
	}
	return result;
}

bool CScriptBuilder::EvaluateCondition(const string &expression, const char *sectionname, int line, bool &outResult)
{
	outResult = false;
	if( Trim(expression).empty() )
	{
		PreprocessorMessage(sectionname, line, asMSGTYPE_ERROR, "#if needs a condition");
		return false;
	}

	// defined(W) and defined W first, so the words they name aren't expanded
	vector<SToken> tokens = Tokenize(engine, expression);
	string withDefined;
	for( size_t n = 0; n < tokens.size(); n++ )
	{
		if( tokens[n].text == "defined" )
		{
			bool parens = n + 1 < tokens.size() && tokens[n + 1].text == "(";
			size_t word = n + (parens ? 2 : 1);
			if( word >= tokens.size() || tokens[word].type != asTC_IDENTIFIER || (parens && (word + 1 >= tokens.size() || tokens[word + 1].text != ")")) )
			{
				PreprocessorMessage(sectionname, line, asMSGTYPE_ERROR, "defined needs a word, as in defined(WORD)");
				return false;
			}
			withDefined += IsWordDefined(tokens[word].text.c_str()) ? " 1" : " 0";
			n = word + (parens ? 1 : 0);
			continue;
		}
		withDefined += " " + tokens[n].text;
	}

	// Then macros; a word left is 1 if it's defined without a value, as #if WORD has always meant, and 0 if it isn't
	int errors = 0;
	set<string> expanding;
	string expanded = ExpandMacros(withDefined, sectionname, line, expanding, errors);
	if( errors > 0 )
		return false;
	tokens = Tokenize(engine, expanded);
	for( size_t n = 0; n < tokens.size(); n++ )
	{
		if( tokens[n].type == asTC_IDENTIFIER )
		{
			tokens[n].type = asTC_VALUE;
			tokens[n].text = IsWordDefined(tokens[n].text.c_str()) ? "1" : "0";
		}
	}

	asINT64 value = 0;
	string error;
	CConditionParser parser(tokens);
	if( !parser.Parse(value, error) )
	{
		PreprocessorMessage(sectionname, line, asMSGTYPE_ERROR, error);
		return false;
	}
	outResult = value != 0;
	return true;
}

END_AS_NAMESPACE


