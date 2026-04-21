# FarmTech Fase 2 - Ir além (R): estatistica + decisao de bomba a partir de telemetria CSV
# Colunas esperadas: umidade, ph_sim, N, P, K, bomba_esp (rotulo gerado pelo firmware / cenario)

resolve_csv_path <- function() {
  cmd <- commandArgs(trailingOnly = FALSE)
  flagged <- cmd[startsWith(cmd, "--file=")]
  if (length(flagged) > 0) {
    script_path <- sub("^--file=", "", flagged[1])
    script_dir <- dirname(normalizePath(script_path))
    return(normalizePath(file.path(script_dir, "..", "data", "telemetria_exemplo.csv")))
  }
  normalizePath(file.path(getwd(), "data", "telemetria_exemplo.csv"), mustWork = FALSE)
}

show_column_stats <- function(values, label) {
  values <- suppressWarnings(as.numeric(values))
  values <- values[!is.na(values)]
  cat(sprintf("\n--- %s ---\n", label))
  if (length(values) == 0) {
    cat("Sem valores numericos validos.\n")
    return(invisible(NULL))
  }
  cat(sprintf("Quantidade: %d\n", length(values)))
  cat(sprintf("Media: %.4f\n", mean(values)))
  if (length(values) < 2) {
    cat("Desvio padrao: NA\n")
  } else {
    cat(sprintf("Desvio padrao: %.4f\n", sd(values)))
  }
  cat(sprintf("Mediana: %.4f\n", median(values)))
  cat(sprintf("Minimo: %.4f\n", min(values)))
  cat(sprintf("Maximo: %.4f\n", max(values)))
}

regra_quantilica <- function(umidade, ph_sim, n, p, k) {
  todos <- (n == 1) & (p == 1) & (k == 1)
  ph_min <- ifelse(todos, 5.0, 5.5)
  ph_max <- ifelse(todos, 7.0, 6.5)
  ph_ok <- (ph_sim >= ph_min) & (ph_sim <= ph_max)

  q1 <- as.numeric(stats::quantile(umidade, probs = 0.25, type = 7, na.rm = TRUE))
  seca <- umidade < q1

  # Heuristica estatistica: irrigar quando amostra esta na cauda inferior de umidade E pH na faixa
  as.integer(seca & ph_ok)
}

main <- function() {
  csv_path <- resolve_csv_path()
  cat("\n=== FarmTech - Irrigacao (analise R) ===\n")
  cat(sprintf("Arquivo: %s\n", csv_path))

  if (!file.exists(csv_path)) {
    cat("CSV nao encontrado. Rode a partir da pasta fase2/cap1 ou use Rscript com --file=.\n")
    return(invisible(NULL))
  }

  dados <- utils::read.csv(csv_path, stringsAsFactors = FALSE, fileEncoding = "UTF-8")
  if (nrow(dados) == 0) {
    cat("CSV sem linhas.\n")
    return(invisible(NULL))
  }

  cat(sprintf("Linhas: %d\n", nrow(dados)))
  cat("\nResumo dos dados (summary):\n")
  print(summary(dados))

  for (col in c("umidade", "ph_sim")) {
    if (col %in% names(dados)) {
      show_column_stats(dados[[col]], sprintf("Estatisticas - %s", col))
    }
  }

  obrigatorias <- c("umidade", "ph_sim", "N", "P", "K")
  faltando <- setdiff(obrigatorias, names(dados))
  if (length(faltando) > 0) {
    cat("\nColunas faltando:", paste(faltando, collapse = ", "), "\n")
    return(invisible(NULL))
  }

  dados$N <- as.integer(dados$N)
  dados$P <- as.integer(dados$P)
  dados$K <- as.integer(dados$K)
  dados$umidade <- as.numeric(dados$umidade)
  dados$ph_sim <- as.numeric(dados$ph_sim)

  dados$bomba_quantil <- regra_quantilica(dados$umidade, dados$ph_sim, dados$N, dados$P, dados$K)

  cat("\n--- Decisao por regra de quantis (1o quartil de umidade + faixa de pH condicionada ao NPK) ---\n")
  print(data.frame(
    linha = seq_len(nrow(dados)),
    bomba_quantil = dados$bomba_quantil
  ))

  if (!"bomba_esp" %in% names(dados)) {
    cat("\nColuna 'bomba_esp' ausente: sem regressao logistica nem concordancia.\n")
    return(invisible(NULL))
  }

  dados$bomba_esp <- as.integer(dados$bomba_esp)
  yvals <- unique(stats::na.omit(dados$bomba_esp))
  if (length(yvals) < 2) {
    cat("\n'bomba_esp' sem variacao (precisa de 0 e 1) para ajustar glm.\n")
    return(invisible(NULL))
  }

  cat("\n--- Regressao logistica: bomba_esp ~ umidade + ph_sim + N + P + K ---\n")
  fit <- tryCatch(
    stats::glm(
      bomba_esp ~ umidade + ph_sim + N + P + K,
      data = dados,
      family = stats::binomial()
    ),
    error = function(e) {
      cat("Erro ao ajustar glm:", conditionMessage(e), "\n")
      NULL
    }
  )

  if (is.null(fit)) {
    return(invisible(NULL))
  }

  print(summary(fit))

  prob <- stats::predict(fit, type = "response")
  dados$bomba_glm <- as.integer(prob >= 0.5)

  cat("\n--- Probabilidades previstas e decisao (limiar 0,5) ---\n")
  print(data.frame(
    linha = seq_len(nrow(dados)),
    prob_irrigar = round(prob, 4),
    bomba_glm = dados$bomba_glm,
    bomba_esp = dados$bomba_esp
  ))

  conc <- mean(dados$bomba_glm == dados$bomba_esp, na.rm = TRUE)
  cat(sprintf("\nConcordancia glm vs bomba_esp: %.1f%%\n", 100 * conc))

  conc_q <- mean(dados$bomba_quantil == dados$bomba_esp, na.rm = TRUE)
  cat(sprintf("Concordancia regra_quantil vs bomba_esp: %.1f%%\n", 100 * conc_q))
}

main()
