# OS-T20 Cricket Simulator

## Project Overview

This project is a multi-threaded T20 cricket match simulator written in C++17, built as part of the Operating Systems course. Every entity in the match (batsmen, bowlers, fielders, and the umpire) is mapped to a concept from OS theory. The match functions as a live operating system where the pitch is the CPU, players are concurrent threads, the ball is a shared resource, and the umpire acts as the kernel and scheduler.

## Installation and Execution

The project is built and executed using a provided shell script that wraps the `make` build system.

**Steps to run:**

1. Open your terminal in the project root directory.
2. Grant execution permissions to the build script:
    ```bash
    chmod +x run.sh
    ```
3. Execute the script
   `bash
./run.sh
`
   The script will compile the C++ binaries using make and automatically start the simulation execution.

## Synchronization and Scheduling

![alt text](img/over.png)

The ball-by-ball output logs validate the threading model, demonstrating mutual exclusion, accurate resource scheduling, and priority-based preemption.

#### Strictly Ordered Execution and Over Quanta

The pitch_mutex ensures that only one bowler thread can access the pitch at any given time. A bowler holds the active state for a strict quantum of six valid deliveries. Invalid deliveries, such as wides, are processed but do not decrement the remaining quantum. The system cleanly rotates the active bowler thread once the quantum is fulfilled.

```
Over 1.4 | Will Jacks -> Jasprit Bumrah | 0 run(s) | Score: 3/1
Over 1.5 | Will Jacks -> Jasprit Bumrah | 1 run(s) [swap] | Score: 4/1
Over 1.W | Will Jacks -> Arshdeep Singh | WIDE +1 | Score: 5/1
Over 1.W | Will Jacks -> Arshdeep Singh | WIDE +1 | Score: 6/1
Over 1.W | Will Jacks -> Arshdeep Singh | WIDE +1 | Score: 7/1
Over 1.6 | Will Jacks -> Arshdeep Singh | WICKET | Score: 7/2
Over 2.1 | Sam Curran -> Jasprit Bumrah | 0 run(s) | Score: 7/2
```

#### End-of-Over Context Switching

At the conclusion of an over, the umpire thread processes a mandatory context switch for the batsmen, swapping the striker and non-striker pointers in the MatchContext.
Plaintext

```
Over 19.6 | Arshdeep Singh -> Will Jacks | 2 run(s) | Score: 150/6
Over 20.1 | Jasprit Bumrah -> Phil Salt | 0 run(s) | Score: 150/6
```

In this sequence, Will Jacks scores an even number of runs on ball 19.6. Under normal ball-by-ball logic, he would retain the strike. The end-of-over routine correctly overrides this, rotating the strike to Phil Salt for the first delivery of over 20.

#### Priority Preemption for Death Specialists

The scheduler dynamically manages bowler workloads based on a combination of thread priority, match intensity, and remaining quota. If a bowler flagged as a death_specialist has fewer than two overs remaining and the match intensity is calculated as low, the scheduler preempts the bowler. This logic reserves the high-priority thread for the critical final overs.
Plaintext

```
Over 18.1 | Jasprit Bumrah -> Phil Salt | 1 run(s) [swap] | Score: 140/6
Over 18.2 | Jasprit Bumrah -> Will Jacks | 0 run(s) | Score: 140/6
...
Over 20.1 | Jasprit Bumrah -> Phil Salt | 0 run(s) | Score: 150/6
Over 20.2 | Jasprit Bumrah -> Phil Salt | 0 run(s) | Score: 150/6
```

Jasprit Bumrah is suspended from the active rotation during the middle overs to preserve his CPU burst capacity. He is then explicitly scheduled for Overs 18 and 20, executing his final operations during the highest-intensity phase of the simulation.

## 8. Deadlock Detection and Prevention

During high-volume scripted testing, standard lock ordering yielded a residual deadlock rate of approximately 0.03%. These edge cases typically involved complex race conditions, such as the striker and non-striker simultaneously requesting opposing pitch resources. The system successfully resolves the following deadlock scenarios:

- Fielder vs. Bowler: Contention over field and pitch mutexes.
- Batsman vs. Fielder: Contention when the ball lands on the pitch.
- Batsman vs. Batsman: Contention over pitch and roster mutexes.
- Faulty Requests: Any irregular resource request occurring during a valid cricket simulation.

To ensure a deadlock-free environment, the system implements a global resource allocation manager utilizing Banker's Algorithm.

### Example 1: Resolving Circular Wait (Batsman vs. Fielder)

**The Deadlock Scenario:** A batsman hits the ball, and it lands within the pitch bounds. To complete a physical run, the batsman (currently holding the pitch mutex) requests the field mutex to reach the opposite crease. Simultaneously, a fielder (currently holding the field mutex) requests the pitch mutex to enter the pitch and retrieve the ball. This mutual dependency creates a classic circular wait.

**Banker's Algorithm Resolution:** When the batsman thread requests the field mutex, the algorithm evaluates the global allocation matrix. It determines that granting this request would prevent the fielder from acquiring the pitch mutex, leaving no safe execution sequence for all threads to complete. The algorithm flags the state as unsafe and denies the request, triggering a match termination to prevent a system freeze.

### Example 2: Preventing Dirty Reads (Unauthorized Scoreboard Access)

**The Deadlock Scenario:** The match scoreboard state is strictly protected by the umpire mutex. If a player thread (such as a fielder holding the field mutex) attempts to read or update the scoreboard concurrently while the umpire thread holds the necessary locks to process state changes, it risks reading inconsistent data or causing a deadlock.

**Banker's Algorithm Resolution:** Under Banker's Algorithm, maximum resource claims are declared at initialization. Only the umpire thread is allocated a maximum claim for the umpire mutex. When a player thread requests this mutex, the algorithm compares the request against the thread's declared maximum claim (which is zero). The request is immediately flagged as invalid and denied without needing to evaluate the global state matrix, ensuring strict data consistency and eliminating the risk of dirty reads.

**Relation to Real World**: Every thread resource request must pass through the Banker's Algorithm safety check. If granting a requested resource would result in an unsafe state, the umpire classifies the request as a rules violation or "foul play." The umpire then intervenes and terminates the match to prevent a system lockup.

**Implementation Details**:

Standard POSIX mutex operations are wrapped with custom deadlock detection (DD) state hooks. These functions (`ddReq`, `ddAcq`, `ddRel`, `ddCondWaitEnter`, `ddCondWaitExit`) interface directly with the global allocation matrix to register requests and verify safe states before proceeding.

```cpp
// Modified: Resource acquisition block. Wrapped standard pitch_mutex locking and condition variable waiting with Banker's Algorithm state hooks.
ddReq(DeadlockState::RES_PITCH);
pthread_mutex_lock(&context->pitch_mutex);
ddAcq(DeadlockState::RES_PITCH);

while (context->match_active && is_striker && !context->ball_delivered) {
    ddCondWaitEnter(DeadlockState::RES_PITCH);
    pthread_cond_wait(&context->pitch_cv, &context->pitch_mutex);
    ddCondWaitExit(DeadlockState::RES_PITCH);
}

if (!context->match_active) {
    ddRel(DeadlockState::RES_PITCH);
    pthread_mutex_unlock(&context->pitch_mutex);
    break;
}
```

## OS to Cricket Mapping

Entity Mapping
| OS Concept | Cricket Equivalent | Implementation Details |
| :--- | :--- | :--- |
| Process/Thread | Player | pthread_create for all 22 players |
| Kernel/Scheduler | Umpire | Master thread orchestrating access |
| CPU | The Pitch | The critical section for ball delivery |
| Shared Memory | Match Context | MatchContext struct accessed by all |

Resource and Synchronization Mapping
| OS Concept | Cricket Equivalent | Implementation Details |
| :--- | :--- | :--- |
| Mutex | Ball/Field Protection | pitch_mutex, field_mutex, roster_mutex |
| Condition Variable | Turn Waiting | pitch_cv, field_cv, umpire_cv, roster_cv |
| Barrier Synchronization | Fielding Phase | Counter ensuring 10 fielders process a hit |
| Producer-Consumer | Bowling and Batting | Bowler produces ball, Striker consumes it |

Process Attribute Mapping
| OS Concept | Cricket Equivalent | Impact on Simulation |
| :--- | :--- | :--- |
| CPU Burst Time | expected_balls | Used by SJF to order batsmen |
| Process Priority | thread_priority | Defines importance for priority scheduling |
| Real-Time Flag | is_death_specialist | High priority in the final overs |
| Resource Generation Rate | Bowling Skills | Defines ball speed, swing, and spin values |
| Interrupt Handling Speed | catching_efficiency | Resolves fielding events |

### Example: `death_specialist` Jaspreet Bumrah

```ini
[player]
name=Jasprit Bumrah
role=BOWLER
strike_rate=16.8
avg=18.4
expected_balls=5
thread_priority=10
is_death_specialist=true
economy=6.5
max_overs=4
fitness=0.91
catching_efficiency=0.82
clutch_factor=0.98
pressure_performance=0.99
batting=0.25
shot_selection=0.30
power_hitting=0.35
pace_skill=0.98
swing_skill=0.95
spin_skill=0.05
spin_quantity=0.05
line_accuracy=0.98
length_control=0.97
```

## Ball Physics Model and Assumptions

We manually ran the simulation mutliple times to tune the parameters of these functions to match the outcomes of real T20 match, including total runs, wickets, ball statistics, expected balls per batsman etc.

### Bowling (`calculateBowling`)

- **Mechanics:** A delivered ball is characterized by three floating-point values: speed (pace), swing, and spin. Each attribute is computed using the base stat plus a uniform random noise variable: `bowler_stat + uniform_random(-5.0, 5.0)`.
- **Assumptions:** All three parameters are calculated independently and vary uniformly. Real-world bowling involves correlated pitch conditions (e.g., a fast bowler generates negligible spin). This is approximated by setting near-zero base stats for opposing skills in the player data files.

### Batting (`calculateBatting`)

- **Mechanics:**
    - **Hit Quarter:** The field is partitioned into 4 quadrants. The batsman hits the ball into one of these quarters using a uniform random distribution.
    - **Wicket Probability:** The probability of a direct wicket (clean-bowled or LBW) is calculated as a constant `0.0005` divided by the player's `batting` stat. This yields a near-zero probability for high-stat batsmen and a slightly higher chance for tailenders. Catches are processed separately.
    - **Exit Velocity:** The speed of the hit ball is calculated as `incoming_ball.speed * power_hitting`. Swing and spin vectors of the hit ball are zeroed out, simulating a straight drive regardless of the delivery trajectory.
- **Assumptions:**
    - Shot selection is entirely random and uninfluenced by the incoming ball trajectory.
    - There is no play-and-miss mechanic. The batsman makes contact on every delivery unless the direct-wicket probability is triggered.

### Fielding (`calculateFielding`)

- **Mechanics:**
    - **Quarter Matching:** A fielder only attempts a catch if their assigned `fielding_quarter` matches the batsman's `hit_quarter`. With 10 fielders distributed across the field, this restricts catch eligibility to approximately 2 to 3 fielders per delivery.
    - **Catch Probability:** Calculated as `catching_efficiency * 0.001 * speed_modifier`. The 0.001 scaling factor limits the base probability to roughly 0.08 to 0.09 per eligible fielder. The `speed_modifier` is reduced to 0.7 for incoming ball speeds exceeding 130.0 units, making fast balls harder to catch.
    - **Run Generation:** If no catch is successfully taken, the final eligible fielder resolves the runs scored via a 50/50 Boolean check (`runs_scored_this_ball = (dis > 0.5) ? 1 : 2`).
- **Assumptions:**
    - Fielding logic strictly covers catching. There are no mechanics for run-outs or boundary-saving actions.
    - Boundaries (fours and sixes) are omitted from the event pool. Capping runs at a maximum of 2 per ball significantly underestimates standard T20 scoring rates.

## Thread Model and Architecture

Each of the 11 batting team players and each of the 11 bowling team players is started as a pthread at the beginning of an innings. All 22 threads run concurrently.

- **Batsman Thread**: Simulates the batting process. It waits until the player is the striker, waits for the ball to be delivered, hits it, and publishes the result to the shared context.

- **Bowler Thread**: Waits for the umpire to signal its turn, generates a ball trajectory, and flags the ball as delivered.

- **Fielder Thread**: Runs for every non-bowling member of the fielding team. They wait for the ball to be in the air, attempt to field it in their assigned quadrant, and decrement a barrier counter.

- **Umpire Thread**: The main orchestrator loop using mutex locks, wait conditions, and broadcasts to manage state transitions.

## Shared Resource Architecture

The `MatchContext` struct represents the shared memory. It holds several critical synchronization primitives:

- `pitch_mutex & pitch_cv`: Protects the pitch. Bowler and batsman synchronize here.

- `field_mutex, field_cv, umpire_cv`: Protects the field state. Fielders and the umpire synchronize here.

- `roster_mutex` & `roster_cv`: Protects the batting order. The umpire updates it while batsmen read.

- Flags: `bowler_turn`, `ball_delivered`, `ball_in_air`, and `ball_dead` ensure atomic state changes.

- `fielders_pending` / `fielders_ready`: A barrier implementation ensuring all 10 fielders process the event before the umpire proceeds.

## Synchronization Protocol

Each ball follows a strict, mutex-protected handshake:

- Umpire acquires the field mutex, waits until fielders are ready from the previous ball, resets the dead ball flag, and releases the lock.

- Umpire acquires the pitch mutex, signals the bowler turn, broadcasts on the pitch condition variable, and releases the lock.

- Bowler thread wakes, calculates physics, sets the ball delivered flag, and broadcasts to wake the striker.

- Striker thread wakes, consumes the ball, computes the hit, sets the ball in air flag, resets fielder counters, and broadcasts to wake the fielders.

- All 10 Fielder threads wake, calculate catching logic based on the _hit quadrant_, and decrement the pending counter. The final fielder signals the umpire and marks the ball as dead.

- Umpire reads runs scored and wicket status, updates the system score, rotates the striker if necessary, and repeats the cycle.

## Scheduling Logic Comparisons

The simulation uses balls as the fundamental unit of progress instead of standard clock time. This ensures deterministic reproducibility and prevents hardware variance from impacting scheduler comparisons. Balls are countable, discrete quanta analogous to CPU time slices

### FCFS (First-Come First-Served)

Players bat in the order loaded from memory.

- **Mechanism**: Processes are served in arrival order regardless of expected burst length.

- **Drawback**: Causes a convoy effect. Tail-enders with low expected balls can block high-value batsmen, reducing total system throughput (runs per over).

### SJF (Shortest Job First)

Players bat ordered by their `expected_balls` stat.

- **Mechanism**: Players with smaller burst lengths are scheduled earlier.

- **Advantage**: Minimizes average waiting time and turnaround time. It clears out short jobs quickly, allowing long, high-throughput jobs to utilize the CPU (pitch) without interruption.

Average Waiting Time Results from Simulator Logs:

- _FCFS Average Waiting Time_: 66.44 Balls

- _SJF Average Waiting Time_: 36.67 Balls

## Physics and Data Model

- Bowling: The ball vector is determined by a combination of the bowler's pace, swing, and spin attributes with uniform random noise added to simulate human variance.

- Batting: Shot quadrant distribution is computed, and exit velocity is derived by multiplying incoming ball speed by the batsman's power hitting modifier.

- Fielding: Fielders check quadrant matching. Catch probability is calculated based on catching efficiency scaled by a speed modifier (faster balls are harder to catch).

## Visualizations and Logs

### Gantt Chart: Thread Execution Over Time

![alt text](img/gantt.png)

**Description**: This chart outlines thread activity across a 120-ball innings. Under the FCFS model, long idle periods are visible for high-priority threads blocked by low-priority ones. The SJF configuration visually demonstrates high-priority threads acquiring the pitch earlier, eliminating the convoy effect.

### Deadlock Detection State Matrix

![alt text](img/deadlock.png)

**Description**: Visual representation of the matrix tracking tool. The logs output periodic checks against pitch_mutex, field_mutex, and roster_mutex. It demonstrates the algorithm verifying the available resource vector against active thread holding patterns to identify circular dependencies.

### SJF vs FCFS Throughput Comparison

![alt text](img/sjffcfs.png)

**Description**: This plot compares the score progression over 20 overs between the two scheduling algorithms. The SJF curve demonstrates a steeper trajectory in the early and middle sections, verifying that optimizing burst order yields higher total system throughput.

## Author Contributions

**Manjot Singh**: Foundational structure, mutex and synchronization logic. Resolved condition variable conflicts.
**Naivadhya Garg**: Implemented Scheduling Algorithms (comparision between SJF and FCFs) and logs. Bowler\Batsman rotation logic
**Garima Sidana**: Deadlock detection and termination algorithm along with deadlock logs. (Banker's algorithm)
**Prabhat Chandra Tiwari**: Provided statistical analysis for realistic matches
**Abhinav Shresth:** implement probabilistic ball and fielding functionality.
