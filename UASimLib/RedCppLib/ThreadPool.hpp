/**
 * @file ThreadPool.hpp
 * @brief Pula wątków roboczych do równoległego wykonywania zadań obliczeniowych.
 *
 * Implementuje klasę `Red::ThreadPool` zarządzającą stałą liczbą wątków roboczych
 * oraz współdzieloną kolejką zadań (FIFO). Pozwala zlecać funkcje bezargumentowe
 * lub z argumentem typu `std::any` (opcjonalnie zwracające wynik) i oczekiwać
 * na ich zakończenie za pomocą uchwytów `DispatchHandle`.
 */

#pragma once

#include "RedCppLib.hpp"

BEGIN_RED_NAMESPACE

/// Pula wątków wykonująca asynchroniczne zadania z kolejki współdzielonej.
class ThreadPool
{
public:
    // ========================================================================
    // Typy sygnatur zlecanych funkcji oraz uchwyt synchronizacji zadania
    // ========================================================================

    /// Funkcja bez argumentów i bez wartości zwracanej.
    using SimpleDispatchFunction = std::function<void()>;

    /// Funkcja bez argumentów zwracająca wynik opakowany w std::any.
    using SimpleReturnDispatchFunction = std::function<std::any()>;

    /// Funkcja przyjmująca pojedynczy argument typu std::any bez wartości zwracanej.
    using VariableDispatchFunction = std::function<void(std::any)>;

    /// Funkcja przyjmująca argument std::any i zwracająca wynik w std::any.
    using VariableReturnDispatchFunction = std::function<std::any(std::any)>;

    /// Uchwyt pojedynczego zleconego zadania, umożliwiający oczekiwanie na jego wynik.
    struct DispatchHandle
    {
        std::mutex m;
        std::condition_variable cv;
        std::any result;
        std::atomic<bool> has_result = false;
        std::atomic<bool> done = false;
        std::atomic<bool> running = false;
        int index;

        /// Blokuje wątek wywołujący do momentu zakończenia powiązanego zadania.
        void Wait()
        {
            while (!running && !done);
            std::unique_lock<std::mutex> lock(m);
            // Jawne porównanie z true zapobiega problemom z konwersją std::atomic<bool> w predykacie.
            cv.wait(lock, [&]()
                {
                    return done == true;
                });
        }

        DispatchHandle()
        {}
    };

protected:
    // ========================================================================
    // Wewnętrzne klasy opakowujące różne warianty wywołań (wzorzec Command)
    // ========================================================================

    /// Abstrakcyjna baza zadania umieszczanego w kolejce puli wątków.
    class DispatchRunner
    {
    public:
        virtual bool CanReturn() = 0;
        virtual std::optional<std::any> Run() = 0;

        std::shared_ptr<DispatchHandle> handle;

        DispatchRunner()
        {
            handle = std::make_shared<DispatchHandle>();
        }
    };

    /// Opakowanie dla zadania bezargumentowego bez wartości zwracanej.
    class DispatchSimpleDispatchFunction : public DispatchRunner
    {
    public:
        SimpleDispatchFunction f;

        DispatchSimpleDispatchFunction(SimpleDispatchFunction f)
        {
            this->f = f;
        }

        virtual bool CanReturn() override
        {
            return false;
        }

        virtual std::optional<std::any> Run() override
        {
            f();
            return std::nullopt;
        }
    };

    /// Opakowanie dla zadania bezargumentowego zwracającego wartość.
    class DispatchSimpleReturnDispatchFunction : public DispatchRunner
    {
    public:
        SimpleReturnDispatchFunction f;

        DispatchSimpleReturnDispatchFunction(SimpleReturnDispatchFunction f)
        {
            this->f = f;
        }

        virtual bool CanReturn() override
        {
            return true;
        }

        virtual std::optional<std::any> Run() override
        {
            return f();
        }
    };

    /// Opakowanie dla zadania przyjmującego dane wejściowe bez wartości zwracanej.
    class DispatchVariableDispatchFunction : public DispatchRunner
    {
    public:
        std::any data;
        VariableDispatchFunction f;

        DispatchVariableDispatchFunction(VariableDispatchFunction f, std::any data)
        {
            this->f = f;
            this->data = data;
        }

        virtual bool CanReturn() override
        {
            return false;
        }

        virtual std::optional<std::any> Run() override
        {
            f(data);
            return std::nullopt;
        }
    };

    /// Opakowanie dla zadania przyjmującego dane wejściowe i zwracającego wynik.
    class DispatchVariableReturnDispatchFunction : public DispatchRunner
    {
    public:
        std::any data;
        VariableReturnDispatchFunction f;

        DispatchVariableReturnDispatchFunction(VariableReturnDispatchFunction f, std::any data)
        {
            this->f = f;
            this->data = data;
        }

        virtual bool CanReturn() override
        {
            return true;
        }

        virtual std::optional<std::any> Run() override
        {
            return f(data);
        }
    };

    // ========================================================================
    // Stan wątków roboczych i kolejka zadań
    // ========================================================================

    /// Struktura opisująca pojedynczy wątek roboczy i jego mechanizm wybudzania.
    struct ThreadState
    {
        std::atomic<bool> ready;
        std::mutex m;
        std::thread thread;
        std::condition_variable v;
        int index;
    };

    std::vector<std::shared_ptr<ThreadState>> threads;
    std::queue<std::shared_ptr<DispatchRunner>> queue;
    std::thread management_thread;
    std::mutex queue_mutex;
    bool kill = false;
    int next_handle_index = 0;
    int next_thread_index = 0;

    /// Główna pętla wątku roboczego: oczekuje na sygnał, pobiera zadania z kolejki i je wykonuje.
    void WorkingThread(std::shared_ptr<ThreadState> state)
    {
        std::unique_lock<std::mutex> lock{ state->m };
        std::shared_ptr<DispatchRunner> dispatch;

        while (!kill)
        {
            state->ready = true;
            state->v.wait(lock);

            if (kill)
            {
                return;
            }

            state->ready = false;

            // Pobieraj zadania z kolejki aż do jej opróżnienia; inny wątek może w międzyczasie pobrać ostatni element.
            while (queue.size() > 0)
            {
                queue_mutex.lock();
                if (queue.size() == 0)
                {
                    queue_mutex.unlock();
                    break;
                }
                dispatch = queue.front();
                queue.pop();
                queue_mutex.unlock();

                dispatch->handle->running = true;
                dispatch->Run();
                dispatch->handle->done = true;
                dispatch->handle->running = false;
                dispatch->handle->has_result = dispatch->CanReturn();
                dispatch->handle->cv.notify_one();

                dispatch = nullptr;
            }
        }
    }

    /// Wybudza wszystkie aktualnie bezczynne (gotowe do pracy) wątki w puli.
    void WakeUpThreads()
    {
        for (auto t : threads)
        {
            if (t->ready)
            {
                t->v.notify_one();
            }
        }
    }

    /// Dodaje pojedyncze zadanie do kolejki i wybudza wątki robocze.
    std::shared_ptr<DispatchHandle> DispatchOne(std::shared_ptr<DispatchRunner> runner)
    {
        Assert(runner != nullptr);

        auto h = std::make_shared<DispatchHandle>();
        runner->handle = h;
        h->index = next_handle_index++;

        queue_mutex.lock();
        queue.push(runner);
        queue_mutex.unlock();

        WakeUpThreads();
        return h;
    }

    /// Dodaje wsadowo wiele zadań do kolejki pod jedną blokadą muteksu.
    std::vector<std::shared_ptr<DispatchHandle>> DispatchMany(std::vector<std::shared_ptr<DispatchRunner>> runners)
    {
        Assert(runners.size() > 0);

        std::vector<std::shared_ptr<DispatchHandle>> ret;
        ret.reserve(runners.size());

        for (auto r : runners)
        {
            Assert(r != nullptr);

            auto h = std::make_shared<DispatchHandle>();
            r->handle = h;
            r->handle->index = next_handle_index++;
            ret.push_back(h);
        }

        queue_mutex.lock();
        for (auto r : runners)
        {
            queue.push(r);
        }
        queue_mutex.unlock();

        WakeUpThreads();
        return ret;
    }

public:
    // ========================================================================
    // Diagnostyka obciążenia puli wątków
    // ========================================================================

    /// Zwraca całkowitą liczbę wątków roboczych w puli.
    int GetNThreads()
    {
        return threads.size();
    }

    /// Zwraca liczbę wątków aktualnie wykonujących zadania.
    int ThreadsRunning()
    {
        int n = 0;
        for (auto& t : threads)
        {
            n += !t->ready;
        }
        return n;
    }

    /// Zwraca liczbę zadań oczekujących w kolejce na przydział do wątku.
    int QueuedTasks()
    {
        int n = 0;
        queue_mutex.lock();
        n = queue.size();
        queue_mutex.unlock();
        return n;
    }

    /// Zwraca łączną liczbę aktywnych oraz oczekujących zadań.
    int TotalTasks()
    {
        return ThreadsRunning() + QueuedTasks();
    }

    // ========================================================================
    // Metody zlecania zadań bez argumentów i bez wartości zwracanej
    // ========================================================================

    /// Zleca pojedyncze zadanie bezargumentowe.
    std::shared_ptr<DispatchHandle> Dispatch(SimpleDispatchFunction function)
    {
        return DispatchOne(std::make_shared<DispatchSimpleDispatchFunction>(function));
    }

    /// Zleca `n` kopii tego samego zadania bezargumentowego.
    std::vector<std::shared_ptr<DispatchHandle>> Dispatch(SimpleDispatchFunction function, int n)
    {
        std::vector<std::shared_ptr<DispatchRunner>> fs;
        fs.reserve(n);
        for (int i = 0; i < n; i++)
        {
            fs.push_back(std::make_shared<DispatchSimpleDispatchFunction>(function));
        }
        return DispatchMany(fs);
    }

    /// Zleca `n` zadań z tablicy wskaźników funkcji bezargumentowych.
    std::vector<std::shared_ptr<DispatchHandle>> Dispatch(SimpleDispatchFunction* function, int n)
    {
        std::vector<std::shared_ptr<DispatchRunner>> fs;
        fs.reserve(n);
        for (int i = 0; i < n; i++)
        {
            fs.push_back(std::make_shared<DispatchSimpleDispatchFunction>(function[i]));
        }
        return DispatchMany(fs);
    }

    /// Zleca wektor zadań bezargumentowych.
    std::vector<std::shared_ptr<DispatchHandle>> Dispatch(const std::vector<SimpleDispatchFunction>& function)
    {
        std::vector<std::shared_ptr<DispatchRunner>> fs;
        fs.reserve(function.size());
        for (int i = 0; i < function.size(); i++)
        {
            fs.push_back(std::make_shared<DispatchSimpleDispatchFunction>(function[i]));
        }
        return DispatchMany(fs);
    }

    // ========================================================================
    // Metody zlecania zadań z argumentem wejściowym (bez wartości zwracanej)
    // ========================================================================

    /// Zleca pojedyncze zadanie z przekazanym argumentem `data`.
    std::shared_ptr<DispatchHandle> Dispatch(VariableDispatchFunction function, std::any data)
    {
        return DispatchOne(std::make_shared<DispatchVariableDispatchFunction>(function, data));
    }

    /// Zleca `n` wywołań tej samej funkcji z identycznym argumentem `data`.
    std::vector<std::shared_ptr<DispatchHandle>> Dispatch(VariableDispatchFunction function, int n, std::any data)
    {
        std::vector<std::shared_ptr<DispatchRunner>> fs;
        fs.reserve(n);
        for (int i = 0; i < n; i++)
        {
            fs.push_back(std::make_shared<DispatchVariableDispatchFunction>(function, data));
        }
        return DispatchMany(fs);
    }

    /// Zleca `n` wywołań funkcji, przekazując jako argument indeks wywołania `0 .. n-1` (pętla równoległa).
    std::vector<std::shared_ptr<DispatchHandle>> DispatchIndexed(VariableDispatchFunction function, int n)
    {
        std::vector<std::shared_ptr<DispatchRunner>> fs;
        fs.reserve(n);
        for (int i = 0; i < n; i++)
        {
            fs.push_back(std::make_shared<DispatchVariableDispatchFunction>(function, i));
        }
        return DispatchMany(fs);
    }

    /// Zleca wektor funkcji ze wspólnym argumentem `data`.
    std::vector<std::shared_ptr<DispatchHandle>> Dispatch(const std::vector<VariableDispatchFunction>& function, std::any data)
    {
        std::vector<std::shared_ptr<DispatchRunner>> fs;
        fs.reserve(function.size());
        for (int i = 0; i < function.size(); i++)
        {
            fs.push_back(std::make_shared<DispatchVariableDispatchFunction>(function[i], data));
        }
        return DispatchMany(fs);
    }

    /// Zleca `n` wywołań funkcji z indywidualnym argumentem `data[i]` dla każdego zadania.
    std::vector<std::shared_ptr<DispatchHandle>> Dispatch(VariableDispatchFunction function, int n, std::vector<std::any> data)
    {
        std::vector<std::shared_ptr<DispatchRunner>> fs;
        fs.reserve(n);
        for (int i = 0; i < n; i++)
        {
            fs.push_back(std::make_shared<DispatchVariableDispatchFunction>(function, data[i]));
        }
        return DispatchMany(fs);
    }

    // ========================================================================
    // Metody zlecania zadań zwracających wartość (bez argumentów)
    // ========================================================================

    /// Zleca `n` wywołań funkcji bezargumentowej zwracającej wynik.
    std::vector<std::shared_ptr<DispatchHandle>> Dispatch(SimpleReturnDispatchFunction function, int n)
    {
        std::vector<std::shared_ptr<DispatchRunner>> fs;
        fs.reserve(n);
        for (int i = 0; i < n; i++)
        {
            fs.push_back(std::make_shared<DispatchSimpleReturnDispatchFunction>(function));
        }
        return DispatchMany(fs);
    }

    /// Zleca `n` funkcji z tablicy wskaźników zwracających wynik.
    std::vector<std::shared_ptr<DispatchHandle>> Dispatch(SimpleReturnDispatchFunction* function, int n)
    {
        std::vector<std::shared_ptr<DispatchRunner>> fs;
        fs.reserve(n);
        for (int i = 0; i < n; i++)
        {
            fs.push_back(std::make_shared<DispatchSimpleReturnDispatchFunction>(function[i]));
        }
        return DispatchMany(fs);
    }

    /// Zleca wektor funkcji bezargumentowych zwracających wynik.
    std::vector<std::shared_ptr<DispatchHandle>> Dispatch(const std::vector<SimpleReturnDispatchFunction>& function)
    {
        return Dispatch((SimpleReturnDispatchFunction*)&function[0], (int)function.size());
    }

    // ========================================================================
    // Metody zlecania zadań z argumentem wejściowym i wartością zwracaną
    // ========================================================================

    /// Zleca `n` wywołań funkcji z argumentem `data` i wartością zwracaną.
    std::vector<std::shared_ptr<DispatchHandle>> Dispatch(VariableReturnDispatchFunction function, int n, std::any data)
    {
        std::vector<std::shared_ptr<DispatchRunner>> fs;
        fs.reserve(n);
        for (int i = 0; i < n; i++)
        {
            fs.push_back(std::make_shared<DispatchVariableReturnDispatchFunction>(function, data));
        }
        return DispatchMany(fs);
    }

    /// Zleca `n` funkcji z tablicy z argumentem `data` i wartością zwracaną.
    std::vector<std::shared_ptr<DispatchHandle>> Dispatch(VariableReturnDispatchFunction* function, int n, std::any data)
    {
        std::vector<std::shared_ptr<DispatchRunner>> fs;
        fs.reserve(n);
        for (int i = 0; i < n; i++)
        {
            fs.push_back(std::make_shared<DispatchVariableReturnDispatchFunction>(function[i], data));
        }
        return DispatchMany(fs);
    }

    /// Zleca wektor funkcji z argumentem `data` i wartością zwracaną.
    std::vector<std::shared_ptr<DispatchHandle>> Dispatch(const std::vector<VariableReturnDispatchFunction>& function, std::any data)
    {
        return Dispatch((VariableReturnDispatchFunction*)&function[0], (int)function.size(), data);
    }

    /// Zleca `n` wywołań funkcji z indywidualnym argumentem `data[i]` i wartością zwracaną.
    std::vector<std::shared_ptr<DispatchHandle>> Dispatch(VariableReturnDispatchFunction function, int n, std::vector<std::any> data)
    {
        std::vector<std::shared_ptr<DispatchRunner>> fs;
        fs.reserve(n);
        for (int i = 0; i < n; i++)
        {
            fs.push_back(std::make_shared<DispatchVariableReturnDispatchFunction>(function, data[i]));
        }
        return DispatchMany(fs);
    }

    /// Zleca `n` funkcji z tablicy z indywidualnymi danymi `data[i]` i wartością zwracaną.
    std::vector<std::shared_ptr<DispatchHandle>> Dispatch(VariableReturnDispatchFunction* function, int n, std::vector<std::any> data)
    {
        std::vector<std::shared_ptr<DispatchRunner>> fs;
        fs.reserve(n);
        for (int i = 0; i < n; i++)
        {
            fs.push_back(std::make_shared<DispatchVariableReturnDispatchFunction>(function[n], data[i]));
        }
        return DispatchMany(fs);
    }

    /// Zleca wektor funkcji z indywidualnymi danymi `data[i]` i wartością zwracaną.
    std::vector<std::shared_ptr<DispatchHandle>> Dispatch(const std::vector<VariableReturnDispatchFunction>& function, std::vector<std::any> data)
    {
        return Dispatch((VariableReturnDispatchFunction*)&function[0], (int)function.size(), data);
    }

    // ========================================================================
    // Konstruktor i destruktor puli wątków
    // ========================================================================

    /// Uruchamia pulę składającą się z `nthreads` wątków roboczych.
    ThreadPool(int nthreads)
    {
        threads.reserve(nthreads);
        for (int i = 0; i < nthreads; i++)
        {
            auto ts = std::make_shared<ThreadState>();
            ts->index = next_thread_index++;
            ts->thread = std::thread(&ThreadPool::WorkingThread, this, ts);
            threads.push_back(ts);
        }
    }

    /// Sygnalizuje zakończenie pracy wszystkim wątkom i oczekuje na ich bezpieczne zamknięcie (`join`).
    ~ThreadPool()
    {
        kill = true;
        for (auto thread : threads)
        {
            thread->v.notify_one();
            thread->thread.join();
        }
    }
};

END_RED_NAMESPACE