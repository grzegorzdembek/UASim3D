/**
 * @file Assert.hpp
 * @brief Mechanizm asercji diagnostycznych oraz zgłaszania błędów krytycznych w RedCppLib.
 *
 * Udostępnia makro `Assert(...)` (obsługujące 0, 1 lub 2 argumenty: warunek oraz
 * opcjonalny komunikat błędu) oraz funkcję `Failure(...)`. W zależności od tego,
 * czy kompilator ma włączoną obsługę wyjątków C++ (`__cpp_exceptions`), błąd
 * skutkuje rzuceniem wyjątku (`AssertionFailureException` / `FailureException`)
 * lub wypisaniem komunikatu na standardowe wyjście i wymuszeniem przerwania programu.
 */

#pragma once

#include "RedCppLib.hpp"

BEGIN_RED_NAMESPACE

#if __cpp_exceptions

#include <exception>

// ============================================================================
// Klasy wyjątków zgłaszanych przy niepowodzeniu asercji lub błędzie krytycznym
// ============================================================================

/// Wyjątek rzucany w przypadku niespełnienia warunku w makrze Assert().
class AssertionFailureException : public std::exception
{
    bool has_condition = false;
    bool has_message = false;
    std::string message;
    std::string condition;
    std::string returnmessage;

public:
    /// Tworzy pusty wyjątek asercji bez szczegółowego opisu.
    AssertionFailureException()
    {}

    /// Tworzy wyjątek asercji zawierający treść niespełnionego warunku oraz komunikat.
    AssertionFailureException(std::string condition, std::string message)
    {
        this->message = message;
        this->has_message = true;
        this->condition = condition;
        this->has_condition = true;
        returnmessage = "Condition failed: ()" + condition + ")" + " Message: (" + message + ")";
    }

    /// Tworzy wyjątek asercji zawierający jedynie treść niespełnionego warunku.
    AssertionFailureException(std::string condition)
    {
        this->condition = condition;
        this->has_condition = true;
        returnmessage = "Condition failed: ()" + condition + ")";
    }
};

/// Wyjątek rzucany przez funkcję Failure() przy wystąpieniu błędu krytycznego.
class FailureException : public std::exception
{
    std::string message;

public:
    /// Tworzy wyjątek błędu krytycznego z opcjonalnym komunikatem tekstowym.
    FailureException(std::string message = "")
    {
        this->message = message;
    }
};

#endif

// ============================================================================
// Funkcje wykonawcze weryfikujące warunki i obsługujące błędy
// ============================================================================

/// Weryfikuje warunek logiczny bez dodatkowych informacji kontekstowych.
inline void _Assertion(bool b = false)
{
    if (b)
    {
        return;
    }

#if __cpp_exceptions
    throw AssertionFailureException();
#else
    printf("Unspecified assertion failure");
    int cause_failure = 1 / 0;
#endif
}

/// Weryfikuje warunek logiczny i zgłasza tekstową postać niespełnionego wyrażenia.
inline void _Assertion(bool b, std::string condition)
{
    if (b)
    {
        return;
    }

#if __cpp_exceptions
    throw AssertionFailureException(condition);
#else
    printf("Assertion failed for condition: ")
        printf(condition.c_str());
    printf("\n"));
    int cause_failure = 1 / 0;
#endif
}

/// Weryfikuje warunek logiczny i zgłasza zarówno wyrażenie, jak i opis błędu.
inline void _Assertion(bool b, std::string condition, std::string message)
{
    if (b)
    {
        return;
    }

#if __cpp_exceptions
    throw AssertionFailureException(condition, message);
#else
    printf("Assertion failed for condition: ")
        printf(condition.c_str());
    printf("\n Message: ");
    printf(message.c_str();
    printf("\n"));
    int cause_failure = 1 / 0;
#endif
}

/// Bezwarunkowo zgłasza błąd krytyczny z podanym komunikatem (np. błąd otwarcia pliku CSV).
inline void Failure(std::string message = "")
{
#if __cpp_exceptions
    throw FailureException(message);
#else
    if (message.size() == 0)
    {
        printf("Unspecified failure!\n");
    }
    else
    {
        printf("Failure: ");
        printf(message.c_str());
        printf("\n");
    }
    int cause_failure = 1 / 0;
#endif
}

// ============================================================================
// Makra preprocesora realizujące przeciążanie makra Assert(...) po liczbie argumentów
// ============================================================================

#define GET_NTH_ARG(_1, _2, _3, _4, N, ...) N
#define COUNT_VARARGS(...) GET_NTH_ARG(__VA_ARGS__, 4, 3, 2, 1)

#define PASTE(a, b) PASTE_I(a, b)
#define PASTE_I(a, b) a##b

/// Uniwersalne makro asercji: przyjmuje sam warunek lub warunek wraz z komunikatem błędu.
#define Assert(...) PASTE(_Assert_, COUNT_VARARGS(__VA_ARGS__)(__VA_ARGS__))

#define _Assert_0() _Assertion()
#define _Assert_1(cond) _Assertion((cond), #cond)
#define _Assert_2(cond, msg) _Assertion((cond), #cond, msg)

END_RED_NAMESPACE