package main

// Betik çalıştırma: aynı anda tek iş, çıktının son satırları bellekte ve son-is.log dosyasında.
// Running scripts: one job at a time, the last output lines in memory and in last-job.log.

import (
	"bufio"
	"context"
	"errors"
	"io"
	"os"
	"os/exec"
	"path/filepath"
	"sync"
	"syscall"
	"time"
)

const keepLines = 400

type job struct {
	mu       sync.Mutex
	name     string
	items    []string
	running  bool
	started  time.Time
	finished time.Time
	exitCode int
	lines    []string
	cancel   context.CancelFunc
	logPath  string
}

type jobState struct {
	Name     string   `json:"name"`
	Items    []string `json:"items,omitempty"`
	Running  bool     `json:"running"`
	Started  string   `json:"started,omitempty"`
	Finished string   `json:"finished,omitempty"`
	ExitCode int      `json:"exitCode"`
	Lines    []string `json:"lines"`
}

var errBusy = errors.New("another job is running")

func (j *job) state() jobState {
	j.mu.Lock()
	defer j.mu.Unlock()
	s := jobState{Name: j.name, Items: append([]string(nil), j.items...), Running: j.running, ExitCode: j.exitCode, Lines: append([]string(nil), j.lines...)}
	if !j.started.IsZero() {
		s.Started = j.started.Format(time.RFC3339)
	}
	if !j.finished.IsZero() {
		s.Finished = j.finished.Format(time.RFC3339)
	}
	return s
}

func (j *job) add(line string, replaceLast bool) {
	j.mu.Lock()
	defer j.mu.Unlock()
	if replaceLast && len(j.lines) > 0 {
		j.lines[len(j.lines)-1] = line
		return
	}
	j.lines = append(j.lines, line)
	if len(j.lines) > keepLines {
		j.lines = j.lines[len(j.lines)-keepLines:]
	}
}

// start betiği arka planda çalıştırır; cleanup iş bitince çağrılır (geçici dosyaları silmek için).
// start runs the script in the background; cleanup runs when the job ends (to remove temp files).
func (j *job) start(name string, cleanup func(), argv ...string) error {
	return j.startItems(name, nil, cleanup, argv...)
}

// startItems start gibi; items işin kapsadığı içerikleri (ön ekleri) kaydeder, panel satırlarda "indiriliyor" gösterir.
// startItems is like start; items records the content (prefixes) the job covers, so the panel can mark rows.
func (j *job) startItems(name string, items []string, cleanup func(), argv ...string) error {
	j.mu.Lock()
	if j.running {
		j.mu.Unlock()
		return errBusy
	}
	ctx, cancel := context.WithCancel(context.Background())
	cmd := exec.CommandContext(ctx, argv[0], argv[1:]...)
	// Kendi süreç grubu: durdurunca alt süreçler (curl) de durur. / own process group so children (curl) stop too.
	cmd.SysProcAttr = &syscall.SysProcAttr{Setpgid: true}
	cmd.Cancel = func() error { return syscall.Kill(-cmd.Process.Pid, syscall.SIGTERM) }
	cmd.WaitDelay = 10 * time.Second
	pr, pw := io.Pipe()
	cmd.Stdout, cmd.Stderr = pw, pw
	cmd.Stdin = nil
	if err := cmd.Start(); err != nil {
		cancel()
		j.mu.Unlock()
		return err
	}
	j.items = items
	j.name, j.running, j.started, j.finished, j.exitCode, j.lines, j.cancel = name, true, time.Now(), time.Time{}, 0, nil, cancel
	j.mu.Unlock()

	logf, _ := os.OpenFile(j.logPath, os.O_CREATE|os.O_TRUNC|os.O_WRONLY, 0o600)
	go func() {
		// curl'ün ilerleme çubuğu satırı \r ile yeniler; \r'den sonraki metin önceki satırın yerine yazılır.
		// curl's progress bar redraws the line with \r; the text after a \r replaces the previous line.
		rd := bufio.NewReaderSize(pr, 64<<10)
		var buf []byte
		replace := false
		for {
			c, err := rd.ReadByte()
			if err != nil {
				if len(buf) > 0 {
					j.add(string(buf), replace)
				}
				break
			}
			if c != '\n' && c != '\r' {
				if len(buf) < 4096 {
					buf = append(buf, c)
				}
				continue
			}
			if len(buf) > 0 || c == '\n' {
				j.add(string(buf), replace)
				if logf != nil && c == '\n' {
					logf.WriteString(string(buf) + "\n")
				}
			}
			buf, replace = buf[:0], c == '\r'
		}
	}()
	go func() {
		err := cmd.Wait()
		pw.Close()
		code := 0
		if err != nil {
			code = -1
			var ee *exec.ExitError
			if errors.As(err, &ee) {
				code = ee.ExitCode()
			}
		}
		if cleanup != nil {
			cleanup()
		}
		time.Sleep(100 * time.Millisecond) // okuyucu son satırları alsın / let the reader take the last lines
		if logf != nil {
			logf.Close()
		}
		j.mu.Lock()
		j.running, j.finished, j.exitCode = false, time.Now(), code
		j.mu.Unlock()
		cancel()
	}()
	return nil
}

func (j *job) stop() bool {
	j.mu.Lock()
	defer j.mu.Unlock()
	if !j.running || j.cancel == nil {
		return false
	}
	j.cancel()
	return true
}

func newJob(dataDir string) *job {
	return &job{logPath: filepath.Join(dataDir, "last-job.log")}
}
