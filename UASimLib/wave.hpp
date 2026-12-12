/**
 * @file wave.hpp
 * @brief Reprezentacja czoła fali akustycznej oraz adaptacyjne zagęszczanie jego siatki.
 *
 * Definiuje klasę `Wave` modelującą rozchodzące się trójwymiarowe czoło fali
 * jako dynamiczną siatkę trójkątów (zainicjowaną jako geodezyjna ikosfera).
 * Zawiera wielowątkowy algorytm adaptacyjnego podziału zbyt dużych trójkątów
 * (`refineIcosahedron_chunked_mt`), mechanizm wygaszania słabych węzłów
 * (`pruneSlowNodes`) oraz obsługę listy przeszkód kolizyjnych w zbiorniku.
 */

#pragma once

#include "UASimLib.hpp"
#include <vector>

 /// Trójwymiarowe czoło fali akustycznej dyskretyzowane za pomocą siatki triangulacyjnej.
class Wave
{
public:
    // ========================================================================
    // Obiekty kolizyjne oraz geometria i stan węzłów siatki falowej
    // ========================================================================

    /// Lista przeszkód i powierzchni kolizyjnych obecnych w środowisku wodnym.
    std::vector<shared_ptr<CollisionObject>> objects;

    /// Bieżące węzły (wierzchołki) siatki czoła fali w przestrzeni 3D.
    std::vector<ray> nodes;

    /// Poprzednie położenia i stany węzłów (wykorzystywane do ciągłej detekcji przecięć).
    std::vector<ray> prev_nodes;

    /// Węzły pomocnicze związane z geometrią mikrofonu.
    std::vector<ray> mic_nodes;

    /// Węzły pomocnicze związane z geometrią źródła dźwięku.
    std::vector<ray> src_nodes;

    /// Topologia trójkątów rozpiętych na wierzchołkach z wektora `nodes`.
    std::vector<Triangle> triangles;

    /// Pamięć podręczna indeksów wierzchołków dzielących krawędzie (klucz krawędzi -> indeks węzła).
    std::unordered_map<uint64_t, int> gEdgeMidCache;

    /// Prekalkulowane prostopadłościany otaczające (AABB) dla obiektów z wektora `objects`.
    std::vector<Red::vec<float, 6>> aabbs;

    /// Flaga sygnalizująca konieczność odbudowy buforów wierzchołków/indeksów w OpenGL.
    bool mesh_dirty = true;

    // ========================================================================
    // Parametry skali przestrzennej siatki i okien czasowych emisji
    // ========================================================================

    /// Średnia długość krawędzi początkowej siatki czoła fali [m].
    float gAvgEdgeLen = 0.0f;

    /// Mnożnik liczby pierścieni strefy martwej wokół źródła.
    int gBlindRings = 9 * 3 * 9 * 27 * 9 * 9 * 9;

    /// Promień strefy martwej wyznaczony jako iloczyn `gBlindRings * gAvgEdgeLen` [m].
    float gBlindRadius = 0.0f;

    /// Odwrotność częstotliwości próbkowania wyjściowego (1 / f_p) [s].
    float inv_fp;

    /// Krok czasowy całkowania fizyki propagacji fali [s].
    float dt;

    /// Liczba okien czasowych sygnału zaplanowanych do zasymulowania.
    int windows_number;

    /// Pakiety próbek sygnału wejściowego podzielone na kolejne okna emisji.
    std::vector<WindowPacket> gWinPackets;

    /// Indeks aktualnie symulowanego okna emisji w wektorze `gWinPackets`.
    int gWinIdx = 0;

    /// Pula wątków roboczych wykorzystywana przy wielowątkowym zagęszczaniu siatki.
    shared_ptr<Red::ThreadPool> thread_pool;

protected:
    /// Kursor postępu przyrostowego przeglądu trójkątów podczas zagęszczania siatki.
    size_t gRefineCursor = 0;

    // ========================================================================
    // Metody pomocnicze tworzące wierzchołki pośrednie na krawędziach siatki
    // ========================================================================

    /// Tworzy nowy węzeł w połowie odcinka między węzłami `a` i `b`, interpolując jego parametry fizyczne.
    int addMidpoint(int a, int b)
    {
        ray midpoint;
        midpoint.position = (nodes[a].position + nodes[b].position) * 0.5f;
        midpoint.energy = (nodes[a].energy + nodes[b].energy) * 0.5f;
        midpoint.tEmit = (nodes[a].tEmit + nodes[b].tEmit) * 0.5f;

        // Uśrednienie kierunku propagacji przy zachowaniu stałej prędkości dźwięku w wodzie
        midpoint.velocity = (nodes[a].velocity + nodes[b].velocity) * 0.5f;
        midpoint.velocity = vec3f::normalized(midpoint.velocity) * SOUND_V;

        midpoint.bounces = nodes[a].bounces;
        midpoint.suppressUntilT = (nodes[a].suppressUntilT + nodes[b].suppressUntilT) * 0.5f;
        midpoint.doppler = (nodes[a].doppler + nodes[b].doppler) * 0.5f;

        nodes.push_back(midpoint);
        return (int)(nodes.size() - 1);
    }

    /// Zwraca indeks węzła dzielącego krawędź (i0, i1) z wykorzystaniem globalnego słownika `gEdgeMidCache`.
    int midpoint_index_nodes_cached(int i0, int i1)
    {
        uint64_t key = edge_key(i0, i1);
        auto it = gEdgeMidCache.find(key);
        if (it != gEdgeMidCache.end())
        {
            return it->second;
        }

        int idx = addMidpoint(i0, i1);
        gEdgeMidCache.emplace(key, idx);
        return idx;
    }

    /// Zwraca indeks węzła dzielącego krawędź (i0, i1) z wykorzystaniem przekazanego słownika `cache`.
    int midpoint_index_nodes(int i0, int i1, std::unordered_map<uint64_t, int>& cache)
    {
        uint64_t key = edge_key(i0, i1);
        auto it = cache.find(key);
        if (it != cache.end())
        {
            return it->second;
        }

        int idx = addMidpoint(i0, i1);
        cache.emplace(key, idx);
        return idx;
    }

public:
    // ========================================================================
    // Adaptacyjne zagęszczanie siatki oraz wygaszanie słabych węzłów
    // ========================================================================

    /// Wielowątkowo dzieli trójkąty o polu przekraczającym `maxArea` na 4 mniejsze trójkąty,
    /// ograniczając liczbę sprawdzanych elementów w pojedynczym wywołaniu do `triBudget`.
    bool refineIcosahedron_chunked_mt(float maxArea,
        size_t triBudget,
        Cuboid_dimensions Cube,
        int threadCount = std::thread::hardware_concurrency())
    {
        if (triangles.empty() || triBudget == 0)
        {
            return false;
        }
        if (threadCount <= 0)
        {
            threadCount = 1;
        }

        // Reset kursora i pamięci podręcznej krawędzi po przebudowie siatki
        if (gRefineCursor > triangles.size())
        {
            gRefineCursor = 0;
            gEdgeMidCache.clear();
        }

        // Porównujemy kwadrat pola (|cross|^2 > (2 * maxArea)^2), aby uniknąć kosztownego pierwiastkowania
        const float area2_threshold = 4.0f * maxArea * maxArea;

        // Połowy wymiarów zbiornika wraz z marginesem bezpieczeństwa przy ścianach
        const float cuboidHalfWidth = Cube.width * 0.5f;
        const float cuboidHalfHeight = Cube.height * 0.5f;
        const float cuboidHalfDepth = Cube.depth * 0.5f;
        const float safetyMargin = 0.5f;

        // Zakres trójkątów rozpatrywanych w bieżącej paczce (budżecie)
        const size_t size0 = triangles.size();
        size_t start = (gRefineCursor < size0 ? gRefineCursor : 0);
        size_t end = std::min(start + triBudget, size0);
        const size_t N = (end > start ? end - start : 0);
        if (N == 0)
        {
            return false;
        }

        threadCount = std::min<int>(threadCount, (int)N);

        if (thread_pool == nullptr)
        {
            thread_pool = make_shared<Red::ThreadPool>(threadCount);
        }

        // Etap 1: Równoległe wyszukiwanie trójkątów przekraczających próg pola powierzchni
        std::vector<std::vector<int>> tl_split(threadCount);
        std::vector<std::vector<Edge>> tl_edges(threadCount);

        auto worker_scan = [&](std::any atid)
            {
                int tid = std::any_cast<int>(atid);
                size_t chunk = (N + threadCount - 1) / threadCount;
                size_t i0 = start + tid * chunk;
                size_t i1 = std::min(end, i0 + chunk);

                auto& split = tl_split[tid];
                auto& edges = tl_edges[tid];
                split.reserve((i1 > i0) ? (i1 - i0) / 2 : 0);
                edges.reserve((i1 > i0) ? 3 * (i1 - i0) / 2 : 0);

                for (size_t i = i0; i < i1; ++i)
                {
                    Triangle t = triangles[i];
                    int a = t.indices[0];
                    int b = t.indices[1];
                    int c = t.indices[2];

                    const vec3f& pa = nodes[a].position;
                    const vec3f& pb = nodes[b].position;
                    const vec3f& pc = nodes[c].position;

                    // Pomijamy podział trójkątów znajdujących się w bezpośrednim sąsiedztwie ścian zbiornika
                    const bool nearWall =
                        (std::fabs(pa.x) > cuboidHalfWidth - safetyMargin) ||
                        (std::fabs(pa.y) > cuboidHalfHeight - safetyMargin) ||
                        (std::fabs(pa.z) > cuboidHalfDepth - safetyMargin) ||
                        (std::fabs(pb.x) > cuboidHalfWidth - safetyMargin) ||
                        (std::fabs(pb.y) > cuboidHalfHeight - safetyMargin) ||
                        (std::fabs(pb.z) > cuboidHalfDepth - safetyMargin) ||
                        (std::fabs(pc.x) > cuboidHalfWidth - safetyMargin) ||
                        (std::fabs(pc.y) > cuboidHalfHeight - safetyMargin) ||
                        (std::fabs(pc.z) > cuboidHalfDepth - safetyMargin);

                    if (nearWall)
                    {
                        continue;
                    }

                    const vec3f ab = pb - pa;
                    const vec3f ac = pc - pa;
                    const vec3f cr = vec3f::cross(ab, ac);
                    const float cr2 = vec3f::dot(cr, cr);

                    if (cr2 > area2_threshold)
                    {
                        split.push_back((int)i);
                        edges.push_back(make_edge(a, b));
                        edges.push_back(make_edge(b, c));
                        edges.push_back(make_edge(c, a));
                    }
                }
            };

        std::vector<std::shared_ptr<Red::ThreadPool::DispatchHandle>> handles =
            thread_pool->DispatchIndexed(worker_scan, threadCount);

        for (auto& h : handles)
        {
            h->Wait();
            Red::Assert(h->done);
        }

        // Etap 2: Scalenie list trójkątów i unikalnych krawędzi z poszczególnych wątków
        std::vector<int> splitIdx;
        std::vector<Edge> edges;
        {
            size_t totalSplit = 0;
            size_t totalEdges = 0;
            for (int t = 0; t < threadCount; ++t)
            {
                totalSplit += tl_split[t].size();
                totalEdges += tl_edges[t].size();
            }

            if (totalSplit == 0)
            {
                gRefineCursor = end < size0 ? end : 0;
                return false;
            }

            splitIdx.reserve(totalSplit);
            edges.reserve(totalEdges);
            for (int t = 0; t < threadCount; ++t)
            {
                splitIdx.insert(splitIdx.end(), tl_split[t].begin(), tl_split[t].end());
                edges.insert(edges.end(), tl_edges[t].begin(), tl_edges[t].end());
                tl_split[t].clear();
                tl_edges[t].clear();
            }
        }

        // Deduplikacja krawędzi przed utworzeniem nowych wierzchołków środkowych
        std::sort(edges.begin(), edges.end(), edge_less);
        edges.erase(std::unique(edges.begin(), edges.end(), edge_eq), edges.end());

        // Etap 3: Sekwencyjne utworzenie nowych węzłów w środkach unikalnych krawędzi
        std::vector<int> edgeMidIdx(edges.size());
        nodes.reserve(nodes.size() + edges.size());
        for (size_t i = 0; i < edges.size(); ++i)
        {
            edgeMidIdx[i] = midpoint_index_nodes_cached(edges[i].a, edges[i].b);
        }

        auto edge_lookup = [&](int u, int v) -> int
            {
                if (u > v)
                {
                    std::swap(u, v);
                }
                const uint64_t key = edge_key(u, v);
                auto it = gEdgeMidCache.find(key);
                return it->second;
            };

        // Etap 4: Równoległa konstrukcja nowej topologii (1 trójkąt -> 4 trójkąty podrzędne)
        std::vector<std::vector<std::pair<int, Triangle>>> tl_replace(threadCount);
        std::vector<std::vector<Triangle>> tl_append(threadCount);

        auto worker_build = [&](std::any atid)
            {
                int tid = std::any_cast<int>(atid);
                size_t M = splitIdx.size();
                size_t chunk = (M + threadCount - 1) / threadCount;
                size_t i0 = tid * chunk;
                size_t i1 = std::min(M, i0 + chunk);

                auto& rep = tl_replace[tid];
                auto& app = tl_append[tid];
                rep.reserve((i1 > i0) ? (i1 - i0) : 0);
                app.reserve((i1 > i0) ? 3 * (i1 - i0) : 0);

                for (size_t k = i0; k < i1; ++k)
                {
                    int ti = splitIdx[k];
                    Triangle t = triangles[ti];
                    int a = t.indices[0];
                    int b = t.indices[1];
                    int c = t.indices[2];

                    int ab = edge_lookup(a, b);
                    int bc = edge_lookup(b, c);
                    int ca = edge_lookup(c, a);

                    // Pierwszy podtrójkąt zastępuje oryginalny wpis, trzy pozostałe są dopisywane
                    rep.emplace_back(ti, Triangle{ {a, ab, ca} });
                    app.push_back({ {b, bc, ab} });
                    app.push_back({ {c, ca, bc} });
                    app.push_back({ {ab, bc, ca} });
                }
            };

        handles = thread_pool->DispatchIndexed(worker_build, threadCount);
        for (auto& h : handles)
        {
            h->Wait();
            Assert(h->done);
        }

        // Etap 5: Zapisanie zaktualizowanej topologii w wektorze `triangles`
        size_t toAppend = 0;
        for (int t = 0; t < threadCount; ++t)
        {
            toAppend += tl_append[t].size();
        }
        triangles.reserve(triangles.size() + toAppend);

        for (int t = 0; t < threadCount; ++t)
        {
            for (auto& p : tl_replace[t])
            {
                triangles[p.first] = p.second;
            }
        }

        for (int t = 0; t < threadCount; ++t)
        {
            triangles.insert(triangles.end(), tl_append[t].begin(), tl_append[t].end());
        }

        // Przesunięcie kursora na kolejną paczkę trójkątów
        gRefineCursor = end;
        if (gRefineCursor >= size0)
        {
            gRefineCursor = 0;
        }

        return true;
    }

    /// Usuwa z siatki węzły, których energia po uwzględnieniu tłumienia geometrycznego
    /// spadła poniżej progu `minEnergy / 200`, oraz przebudowuje topologię trójkątów.
    /// Zwraca liczbę usuniętych węzłów.
    int pruneSlowNodes(float minEnergy, float time_passed)
    {
        if (nodes.empty())
        {
            return 0;
        }

        float thr2 = std::abs(minEnergy) / 200.0f;
        if (thr2 <= 0)
        {
            thr2 = 0.05f;
        }

        const size_t N = nodes.size();
        std::vector<int> remap(N, -1);
        std::vector<ray> kept;
        kept.reserve(N);

        // Filtracja węzłów z uwzględnieniem spadku amplitudy wraz z przebytym dystansem r = c * t
        for (size_t i = 0; i < N; ++i)
        {
            float p = nodes[i].energy;
            float r = time_passed * SOUND_V;
            float E = std::abs(nodes[i].energy);
            if (r > 1)
            {
                E = p / (r);
            }

            bool EnergyEnough = (E >= thr2);
            if (EnergyEnough)
            {
                remap[i] = (int)kept.size();
                ray cp = nodes[i];
                kept.push_back(cp);
            }
        }

        // Zachowanie wyłącznie tych trójkątów, których wszystkie trzy wierzchołki przetrwały
        std::vector<Triangle> newTris;
        newTris.reserve(triangles.size());
        for (const auto& t : triangles)
        {
            int na = remap[t.indices[0]];
            int nb = remap[t.indices[1]];
            int nc = remap[t.indices[2]];
            if (na >= 0 && nb >= 0 && nc >= 0)
            {
                newTris.push_back({ {na, nb, nc} });
            }
        }

        nodes.swap(kept);
        triangles.swap(newTris);

        // Unieważnienie pamięci podręcznej podziału i oznaczenie buforów GPU do odświeżenia
        gRefineCursor = 0;
        gEdgeMidCache.clear();
        mesh_dirty = true;

        return (int)(N - nodes.size());
    }

    /// Natychmiast usuwa wszystkie węzły i trójkąty czoła fali (narzędzie diagnostyczne).
    void killAllNodes()
    {
        nodes.clear();
        triangles.clear();

        gRefineCursor = 0;
        gEdgeMidCache.clear();
        mesh_dirty = true;
    }

    // ========================================================================
    // Inicjalizacja czoła fali dla nowego okna emisji oraz zarządzanie sceną
    // ========================================================================

    /// Inicjuje sferyczne czoło fali (ikosferę o podziale SUBDIV = 2) wokół aktualnej pozycji `source`
    /// dla okna czasowego `index` (domyślnie bieżącego `gWinIdx`).
    void Begin(const SoundSource& source, int index = -1, float radius = DEFAULT_INITIAL_WAVE_RADIUS)
    {
        if (index != -1)
        {
            gWinIdx = index;
        }
        WindowPacket& packet = gWinPackets[gWinIdx];

        // Poziom podziału ikosfery (SUBDIV = 2 daje 20 * 4^2 = 320 trójkątów początkowych)
        constexpr int SUBDIV = 2;

        // 12 bazowych wierzchołków dwudziestościanu foremnego na sferze o promieniu `radius`
        const float t = (1.0f + std::sqrt(5.0f)) * 0.5f;
        std::vector<vec3f> verts =
        {
            vec3f::normalized(vec3f{-1, t, 0}),
            vec3f::normalized(vec3f{1, t, 0}),
            vec3f::normalized(vec3f{-1, -t, 0}),
            vec3f::normalized(vec3f{1, -t, 0}),

            vec3f::normalized(vec3f{0, -1, t}),
            vec3f::normalized(vec3f{0, 1, t}),
            vec3f::normalized(vec3f{0, -1, -t}),
            vec3f::normalized(vec3f{0, 1, -t}),

            vec3f::normalized(vec3f{t, 0, -1}),
            vec3f::normalized(vec3f{t, 0, 1}),
            vec3f::normalized(vec3f{-t, 0, -1}),
            vec3f::normalized(vec3f{-t, 0, 1}),
        };

        for (auto& v : verts)
        {
            v *= radius;
        }

        // 20 trójkątnych ścian dwudziestościanu
        std::vector<vec3i> faces =
        {
            {0, 11, 5}, {0, 5, 1}, {0, 1, 7}, {0, 7, 10}, {0, 10, 11},
            {1, 5, 9}, {5, 11, 4}, {11, 10, 2}, {10, 7, 6}, {7, 1, 8},
            {3, 9, 4}, {3, 4, 2}, {3, 2, 6}, {3, 6, 8}, {3, 8, 9},
            {4, 9, 5}, {2, 4, 11}, {6, 2, 10}, {8, 6, 7}, {9, 8, 1}
        };

        // Zagęszczenie siatki sferycznej poprzez podział każdego trójkąta na 4 mniejsze
        for (int s = 0; s < SUBDIV; ++s)
        {
            std::unordered_map<uint64_t, int> cache;
            std::vector<vec3i> new_faces;
            new_faces.reserve(faces.size() * 4);

            for (const auto& f : faces)
            {
                int i0 = f.x;
                int i1 = f.y;
                int i2 = f.z;

                int a = midpoint_index(i0, i1, verts, cache, radius);
                int b = midpoint_index(i1, i2, verts, cache, radius);
                int c = midpoint_index(i2, i0, verts, cache, radius);

                new_faces.push_back({ i0, a, c });
                new_faces.push_back({ i1, b, a });
                new_faces.push_back({ i2, c, b });
                new_faces.push_back({ a, b, c });
            }
            faces.swap(new_faces);
        }

        // Utworzenie węzłów fali propagujących się radialnie na zewnątrz ze źródła
        nodes.reserve(verts.size());
        vec3f buf2 = vec3f{ source.src_x, source.src_y, source.src_z };
        int i = 0;

        for (const auto& p : verts)
        {
            ray nd;
            nd.position = p;
            nd.velocity = vec3f::normalized(p) * SOUND_V;
            nd.position += buf2;
            nd.doppler = vec3f::length(nd.velocity) + vec3f::length(source.velocity);
            nd.energy = packet.amplitude;
            nd.tEmit = packet.tEmit;
            nd.seedId = i++;

            nodes.push_back(nd);
        }

        // Zapisanie topologii trójkątów czoła fali
        triangles.reserve(faces.size());
        for (const auto& f : faces)
        {
            triangles.push_back({ {f.x, f.y, f.z} });
        }

        gAvgEdgeLen = computeAvgEdgeLen(verts, faces);
        gBlindRadius = gBlindRings * gAvgEdgeLen;
    }

    /// Rejestruje obiekt kolizyjny w scenie oraz zapisuje jego bryłę otaczającą AABB.
    void AddCollisionObject(shared_ptr<CollisionObject> object)
    {
        objects.push_back(object);
        Red::vec<float, 6> aabb;
        object->GetAABB(aabb);
        aabbs.push_back(aabb);
    }

    /// Inicjalizuje obiekt fali parametrami dyskretyzacji czasowej oraz pakietami okien sygnału.
    Wave(float frequency, float delta_step, int windows, std::vector<WindowPacket> packets)
    {
        inv_fp = frequency;
        dt = delta_step;
        windows_number = windows;
        gWinPackets = packets;
    }
};